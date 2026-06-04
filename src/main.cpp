#include <cstdlib>
#include <iostream>
#include <string>
#include <httplib.h>
#include <nlohmann/json.hpp>
#include "store.hpp"
#include "content.hpp"
#include "util.hpp"

using json = nlohmann::json;

// Pull the bearer token out of the Authorization header.
static std::string bearer(const httplib::Request& req) {
    auto it = req.headers.find("Authorization");
    if (it == req.headers.end()) return "";
    const std::string& v = it->second;
    if (v.rfind("Bearer ", 0) == 0) return v.substr(7);
    return v;
}

static void send_json(httplib::Response& res, int status, const json& body) {
    res.status = status;
    res.set_content(body.dump(), "application/json");
}

int main(int argc, char** argv) {
    const char* env_port    = std::getenv("PORT");
    const char* env_db      = std::getenv("PAPERO_DB");
    const char* env_content = std::getenv("PAPERO_CONTENT");
    const char* env_public  = std::getenv("PAPERO_PUBLIC");

    int port = env_port ? std::atoi(env_port) : 8080;
    std::string db_path      = env_db      ? env_db      : "papero_data";
    std::string content_path = env_content ? env_content : "content/courses.json";
    std::string public_dir   = env_public  ? env_public  : "public";

    std::unique_ptr<Store> store;
    std::unique_ptr<Content> content;
    try {
        store   = std::make_unique<Store>(db_path);
        content = std::make_unique<Content>(content_path);
    } catch (const std::exception& e) {
        std::cerr << "fatal: " << e.what() << "\n";
        return 1;
    }

    httplib::Server svr;
    svr.set_mount_point("/", public_dir);

    // Resolve the caller to a username, or "" if unauthenticated.
    auto auth = [&](const httplib::Request& req) -> std::string {
        return store->session_user(bearer(req));
    };

    // ---- POST /api/register ------------------------------------------
    svr.Post("/api/register", [&](const httplib::Request& req, httplib::Response& res) {
        json body = json::parse(req.body, nullptr, false);
        if (body.is_discarded() || !body.contains("username") || !body.contains("password"))
            return send_json(res, 400, {{"error", "username/password required"}});
        std::string user = body["username"].get<std::string>();
        std::string pass = body["password"].get<std::string>();
        if (user.size() < 3 || user.size() > 24)
            return send_json(res, 400, {{"error", "사용자명은 3~24자여야 합니다"}});
        if (pass.size() < 4)
            return send_json(res, 400, {{"error", "비밀번호는 4자 이상이어야 합니다"}});

        std::lock_guard<std::mutex> lk(store->mutex());
        if (store->user_exists(user))
            return send_json(res, 409, {{"error", "이미 존재하는 사용자명입니다"}});
        json u = store->create_user(user, pass);
        std::string token = store->new_session(user);
        send_json(res, 200, {{"token", token}, {"user", store->profile(u)}});
    });

    // ---- POST /api/login ---------------------------------------------
    svr.Post("/api/login", [&](const httplib::Request& req, httplib::Response& res) {
        json body = json::parse(req.body, nullptr, false);
        if (body.is_discarded() || !body.contains("username") || !body.contains("password"))
            return send_json(res, 400, {{"error", "username/password required"}});
        std::string user = body["username"].get<std::string>();
        std::string pass = body["password"].get<std::string>();

        std::lock_guard<std::mutex> lk(store->mutex());
        json u = store->get_user(user);
        if (u.is_null() || u.is_discarded())
            return send_json(res, 401, {{"error", "사용자명 또는 비밀번호가 올바르지 않습니다"}});
        std::string expect = util::sha256_hex(u.value("salt", ""), pass);
        if (!util::secure_equal(expect, u.value("hash", "")))
            return send_json(res, 401, {{"error", "사용자명 또는 비밀번호가 올바르지 않습니다"}});
        std::string token = store->new_session(user);
        send_json(res, 200, {{"token", token}, {"user", store->profile(u)}});
    });

    // ---- POST /api/logout --------------------------------------------
    svr.Post("/api/logout", [&](const httplib::Request& req, httplib::Response& res) {
        store->drop_session(bearer(req));
        send_json(res, 200, {{"ok", true}});
    });

    // ---- GET /api/me -------------------------------------------------
    svr.Get("/api/me", [&](const httplib::Request& req, httplib::Response& res) {
        std::string user = auth(req);
        if (user.empty()) return send_json(res, 401, {{"error", "로그인이 필요합니다"}});
        std::lock_guard<std::mutex> lk(store->mutex());
        send_json(res, 200, {{"user", store->profile(store->get_user(user))}});
    });

    // ---- GET /api/courses --------------------------------------------
    svr.Get("/api/courses", [&](const httplib::Request&, httplib::Response& res) {
        send_json(res, 200, {{"courses", content->catalogue()}});
    });

    // ---- GET /api/lesson?course=..&lesson=.. -------------------------
    svr.Get("/api/lesson", [&](const httplib::Request& req, httplib::Response& res) {
        std::string user = auth(req);
        if (user.empty()) return send_json(res, 401, {{"error", "로그인이 필요합니다"}});
        std::string cid = req.get_param_value("course");
        std::string lid = req.get_param_value("lesson");
        json l = content->lesson(cid, lid);
        if (l.is_null()) return send_json(res, 404, {{"error", "레슨을 찾을 수 없습니다"}});
        send_json(res, 200, {{"lesson", l}});
    });

    // ---- POST /api/lesson/complete -----------------------------------
    // Body: {course, lesson, answers:[idx,...]}. The server is the source of
    // truth for grading, XP, hearts and streaks.
    svr.Post("/api/lesson/complete", [&](const httplib::Request& req, httplib::Response& res) {
        std::string user = auth(req);
        if (user.empty()) return send_json(res, 401, {{"error", "로그인이 필요합니다"}});
        json body = json::parse(req.body, nullptr, false);
        if (body.is_discarded() || !body.contains("course") || !body.contains("lesson"))
            return send_json(res, 400, {{"error", "course/lesson required"}});
        std::string cid = body["course"].get<std::string>();
        std::string lid = body["lesson"].get<std::string>();
        if (!content->lesson_exists(cid, lid))
            return send_json(res, 404, {{"error", "레슨을 찾을 수 없습니다"}});

        std::vector<int> answers;
        if (body.contains("answers") && body["answers"].is_array())
            for (const auto& a : body["answers"]) answers.push_back(a.get<int>());
        std::vector<int> key = content->answer_key(cid, lid);

        int correct = 0, wrong = 0;
        std::vector<bool> results;
        for (size_t i = 0; i < key.size(); ++i) {
            bool ok = (i < answers.size()) && answers[i] == key[i];
            results.push_back(ok);
            if (ok) ++correct; else ++wrong;
        }

        std::lock_guard<std::mutex> lk(store->mutex());
        json u = store->get_user(user);
        store->regen_hearts(u);

        int hearts = u.value("hearts", Store::kMaxHearts);
        if (hearts <= 0)
            return send_json(res, 403, {{"error", "하트가 부족합니다. 잠시 후 다시 시도하세요"},
                                        {"user", store->profile(u)}});

        // Each wrong answer costs a heart, floored at zero.
        hearts = std::max(0, hearts - wrong);
        if (wrong > 0 && u.value("hearts", Store::kMaxHearts) >= Store::kMaxHearts)
            u["heartsTs"] = util::now_ts(); // start the regen clock on first loss
        u["hearts"] = hearts;

        // A lesson must be cleared without running out of hearts to count.
        bool passed = (hearts > 0) || (wrong == 0);
        int earned = 0;
        bool firstClear = false;
        if (passed) {
            std::string cidStr = cid, lidStr = lid;
            json& prog = u["progress"];
            if (!prog.contains(cidStr)) prog[cidStr] = json::array();
            bool already = false;
            for (const auto& done : prog[cidStr])
                if (done.get<std::string>() == lidStr) { already = true; break; }
            if (!already) {
                prog[cidStr].push_back(lidStr);
                firstClear = true;
                earned = content->lesson_xp(cid, lid);
            } else {
                earned = content->lesson_xp(cid, lid) / 2; // review reward
            }
            u["xp"] = u.value("xp", 0) + earned;

            // Streak: advance once per UTC day of activity.
            long today = util::today_day();
            long last  = u.value("lastDay", 0L);
            if (last != today) {
                u["streak"] = (last == today - 1) ? u.value("streak", 0) + 1 : 1;
                u["lastDay"] = today;
            }
        }
        store->put_user(u);

        send_json(res, 200, {
            {"passed",     passed},
            {"correct",    correct},
            {"total",      (int)key.size()},
            {"results",    results},
            {"xpEarned",   earned},
            {"firstClear", firstClear},
            {"user",       store->profile(u)},
        });
    });

    // ---- GET /api/leaderboard ----------------------------------------
    svr.Get("/api/leaderboard", [&](const httplib::Request&, httplib::Response& res) {
        send_json(res, 200, {{"leaderboard", store->leaderboard(20)}});
    });

    std::cout << "📚 papero listening on http://0.0.0.0:" << port
              << "  (db=" << db_path << ")\n";
    if (!svr.listen("0.0.0.0", port)) {
        std::cerr << "fatal: could not bind port " << port << "\n";
        return 1;
    }
    return 0;
}
