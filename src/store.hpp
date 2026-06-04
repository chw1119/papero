#pragma once
#include <string>
#include <vector>
#include <mutex>
#include <algorithm>
#include <memory>
#include <rocksdb/db.h>
#include <nlohmann/json.hpp>
#include "util.hpp"

using json = nlohmann::json;

// Thin persistence layer over a single RocksDB instance.
//
// Key layout (prefix-namespaced so a single column family is enough):
//   u:<username>  -> user JSON document
//   t:<token>     -> username (session lookup)
//
// Hearts regenerate over wall-clock time; streaks advance per UTC day.
class Store {
public:
    // Tunables for the gamification economy.
    static constexpr int   kMaxHearts        = 5;
    static constexpr long  kHeartRegenSecs    = 30 * 60; // one heart / 30 min

    explicit Store(const std::string& path) {
        rocksdb::Options opts;
        opts.create_if_missing = true;
        rocksdb::DB* raw = nullptr;
        rocksdb::Status s = rocksdb::DB::Open(opts, path, &raw);
        if (!s.ok()) throw std::runtime_error("RocksDB open failed: " + s.ToString());
        db_.reset(raw);
    }

    // ---- user records -------------------------------------------------

    bool user_exists(const std::string& username) {
        std::string v;
        return db_->Get(rocksdb::ReadOptions(), "u:" + username, &v).ok();
    }

    // Returns the stored user document, or null json if absent.
    json get_user(const std::string& username) {
        std::string v;
        if (!db_->Get(rocksdb::ReadOptions(), "u:" + username, &v).ok())
            return json(nullptr);
        return json::parse(v, nullptr, false);
    }

    void put_user(const json& user) {
        db_->Put(rocksdb::WriteOptions(),
                 "u:" + user["username"].get<std::string>(), user.dump());
    }

    // Create a brand-new player with a fresh wallet of hearts.
    json create_user(const std::string& username, const std::string& password) {
        std::string salt = util::random_hex(16);
        json u = {
            {"username",   username},
            {"salt",       salt},
            {"hash",       util::sha256_hex(salt, password)},
            {"xp",         0},
            {"streak",     0},
            {"lastDay",    0},          // UTC day of last completed lesson
            {"hearts",     kMaxHearts},
            {"heartsTs",   util::now_ts()},
            {"progress",   json::object()}, // courseId -> [lessonId, ...]
        };
        put_user(u);
        return u;
    }

    // ---- sessions -----------------------------------------------------

    std::string new_session(const std::string& username) {
        std::string token = util::random_hex(24);
        db_->Put(rocksdb::WriteOptions(), "t:" + token, username);
        return token;
    }

    std::string session_user(const std::string& token) {
        std::string v;
        if (token.empty()) return "";
        if (!db_->Get(rocksdb::ReadOptions(), "t:" + token, &v).ok()) return "";
        return v;
    }

    void drop_session(const std::string& token) {
        db_->Delete(rocksdb::WriteOptions(), "t:" + token);
    }

    // ---- hearts / streak mechanics -----------------------------------

    // Lazily credit any hearts earned since heartsTs. Mutates `u` in place.
    void regen_hearts(json& u) {
        int hearts = u.value("hearts", kMaxHearts);
        if (hearts >= kMaxHearts) { u["heartsTs"] = util::now_ts(); return; }
        long ts = u.value("heartsTs", util::now_ts());
        long elapsed = util::now_ts() - ts;
        if (elapsed < kHeartRegenSecs) return;
        int gained = (int)(elapsed / kHeartRegenSecs);
        hearts = std::min(kMaxHearts, hearts + gained);
        u["hearts"] = hearts;
        // Keep the remainder so progress toward the next heart isn't lost.
        u["heartsTs"] = (hearts >= kMaxHearts)
            ? util::now_ts()
            : ts + (long)gained * kHeartRegenSecs;
    }

    // Public profile view (no secrets), with hearts regenerated.
    json profile(json u) {
        regen_hearts(u);
        put_user(u);
        long ts = u.value("heartsTs", util::now_ts());
        int hearts = u.value("hearts", kMaxHearts);
        long next = (hearts >= kMaxHearts) ? 0
                   : std::max(0L, kHeartRegenSecs - (util::now_ts() - ts));
        return {
            {"username",       u["username"]},
            {"xp",             u.value("xp", 0)},
            {"streak",         u.value("streak", 0)},
            {"hearts",         hearts},
            {"maxHearts",      kMaxHearts},
            {"nextHeartSecs",  next},
            {"progress",       u.value("progress", json::object())},
        };
    }

    // ---- leaderboard --------------------------------------------------

    json leaderboard(int limit) {
        std::vector<json> rows;
        std::unique_ptr<rocksdb::Iterator> it(
            db_->NewIterator(rocksdb::ReadOptions()));
        for (it->Seek("u:"); it->Valid(); it->Next()) {
            auto key = it->key().ToString();
            if (key.rfind("u:", 0) != 0) break;
            json u = json::parse(it->value().ToString(), nullptr, false);
            if (u.is_discarded()) continue;
            rows.push_back({
                {"username", u.value("username", "")},
                {"xp",       u.value("xp", 0)},
                {"streak",   u.value("streak", 0)},
            });
        }
        std::sort(rows.begin(), rows.end(), [](const json& a, const json& b) {
            return a.value("xp", 0) > b.value("xp", 0);
        });
        if ((int)rows.size() > limit) rows.resize(limit);
        return rows;
    }

    std::mutex& mutex() { return mu_; }

private:
    std::unique_ptr<rocksdb::DB> db_;
    std::mutex mu_; // serialize read-modify-write on user docs
};
