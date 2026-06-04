# 📚 papero

**논문을 게임처럼 학습하는 듀오링고 스타일 웹 서비스.**

유명 논문을 짧은 레슨으로 쪼개 요약·설명을 보여주고, 객관식 퀴즈로 이해를
확인합니다. XP·연속 학습(스트릭)·하트·리더보드로 게임화되어 있습니다.
저사양 서버에서도 돌아가도록 **C++ + RocksDB** 단일 바이너리로 만들었습니다.

## 기능
- 🔐 회원가입 / 로그인 (SHA-256 + salt, 세션 토큰)
- 📖 논문 코스 → 레슨 → 객관식 퀴즈 (요약 + 더 알아보기 + 문제)
- ⭐ XP · 🔥 연속 학습(스트릭) · ❤️ 하트(틀리면 차감, 시간당 회복)
- 🏆 전체 XP 리더보드
- 채점·XP·하트·스트릭은 모두 **서버가 권위 있게 계산** (클라 조작 방지)

수록 논문: *Attention Is All You Need*, *ResNet*, *BERT*.
콘텐츠는 [`content/courses.json`](content/courses.json) 한 파일만 편집하면 추가됩니다.

## 기술 스택
| 영역 | 사용 |
|------|------|
| HTTP 서버 | C++17 + [cpp-httplib](https://github.com/yhirose/cpp-httplib) (단일 헤더) |
| 저장소 | [RocksDB](https://rocksdb.org/) (key-value, 디스크 영속) |
| JSON | [nlohmann/json](https://github.com/nlohmann/json) (단일 헤더) |
| 해싱 | OpenSSL (SHA-256) |
| 프론트엔드 | 순수 HTML/CSS/JS (빌드 도구 없음) |

## 로컬 실행
```bash
sudo apt-get install -y build-essential cmake librocksdb-dev libssl-dev zlib1g-dev
./run.sh                 # → http://localhost:8080
```
환경변수: `PORT`, `PAPERO_DB`, `PAPERO_CONTENT`, `PAPERO_PUBLIC`.

## 서버 배포
대상 서버에서 직접 실행하세요 (systemd 서비스로 등록 + 부팅 시 자동 시작):
```bash
git clone <this-repo> papero && cd papero
sudo ./deploy.sh         # PORT=80 sudo ./deploy.sh 로 포트 지정 가능
```

## API
| 메서드 | 경로 | 설명 |
|--------|------|------|
| POST | `/api/register` | 회원가입 → `{token, user}` |
| POST | `/api/login` | 로그인 → `{token, user}` |
| POST | `/api/logout` | 세션 종료 |
| GET | `/api/me` | 내 프로필/진행도 |
| GET | `/api/courses` | 코스·레슨 목록 |
| GET | `/api/lesson?course=&lesson=` | 레슨 본문 + 퀴즈 |
| POST | `/api/lesson/complete` | 답안 채점·XP·하트·스트릭 갱신 |
| GET | `/api/leaderboard` | XP 상위 20명 |

인증이 필요한 요청은 `Authorization: Bearer <token>` 헤더를 보냅니다.

## 저장소 키 구조 (RocksDB)
```
u:<username>  → 사용자 문서(JSON: xp, streak, hearts, progress, salt, hash)
t:<token>     → 세션 → username
```
