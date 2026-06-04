// ---- tiny client-side app for papero ------------------------------------
const App = {
  token: localStorage.getItem('papero_token') || '',
  user: null,
  courses: [],
};

const $ = (sel) => document.querySelector(sel);
const el = (html) => { const t = document.createElement('template'); t.innerHTML = html.trim(); return t.content.firstChild; };
const esc = (s) => String(s).replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));

async function api(path, opts = {}) {
  const headers = { 'Content-Type': 'application/json' };
  if (App.token) headers['Authorization'] = 'Bearer ' + App.token;
  const res = await fetch('/api' + path, { ...opts, headers });
  const data = await res.json().catch(() => ({}));
  if (!res.ok) throw new Error(data.error || ('오류 ' + res.status));
  return data;
}

function toast(msg) {
  const t = $('#toast');
  t.textContent = msg;
  t.classList.remove('hidden');
  clearTimeout(toast._t);
  toast._t = setTimeout(() => t.classList.add('hidden'), 2200);
}

function setStats(u) {
  App.user = u;
  $('#s-streak').textContent = u.streak;
  $('#s-xp').textContent = u.xp;
  $('#s-hearts').textContent = u.hearts;
}

// ---- routing -------------------------------------------------------------
function go(view, arg) {
  if (!App.token && view !== 'auth') return renderAuth();
  ({ courses: renderCourses, board: renderBoard, auth: renderAuth }[view] || renderCourses)(arg);
}

// ---- auth ----------------------------------------------------------------
function renderAuth(mode = 'login') {
  $('#topbar').classList.add('hidden');
  const isLogin = mode === 'login';
  $('#app').innerHTML = '';
  const card = el(`
    <div class="auth-card">
      <h1>📚 papero</h1>
      <p class="tag">논문을 게임처럼 — 한 레슨씩 정복하세요</p>
      <input id="u" placeholder="사용자명" autocomplete="username" />
      <input id="p" type="password" placeholder="비밀번호" autocomplete="current-password" />
      <div class="err" id="autherr"></div>
      <button class="btn-primary" id="go">${isLogin ? '로그인' : '회원가입'}</button>
      <p class="switch">${isLogin ? '계정이 없나요?' : '이미 계정이 있나요?'}
        <a id="swap">${isLogin ? '회원가입' : '로그인'}</a></p>
    </div>`);
  $('#app').appendChild(card);
  $('#swap').onclick = () => renderAuth(isLogin ? 'register' : 'login');
  const submit = async () => {
    const username = $('#u').value.trim();
    const password = $('#p').value;
    try {
      const data = await api(isLogin ? '/login' : '/register', {
        method: 'POST', body: JSON.stringify({ username, password }),
      });
      App.token = data.token;
      localStorage.setItem('papero_token', App.token);
      setStats(data.user);
      enterApp();
    } catch (e) { $('#autherr').textContent = e.message; }
  };
  $('#go').onclick = submit;
  $('#p').onkeydown = (e) => { if (e.key === 'Enter') submit(); };
}

function logout() {
  api('/logout', { method: 'POST' }).catch(() => {});
  App.token = '';
  localStorage.removeItem('papero_token');
  renderAuth();
}

function enterApp() {
  $('#topbar').classList.remove('hidden');
  setStats(App.user);
  renderCourses();
}

// ---- course list ---------------------------------------------------------
async function renderCourses() {
  $('#topbar').classList.remove('hidden');
  const { courses } = await api('/courses');
  App.courses = courses;
  const me = await api('/me');
  setStats(me.user);
  const progress = me.user.progress || {};

  const wrap = el('<div></div>');
  wrap.appendChild(el('<h2 class="section">📚 논문 코스</h2>'));
  for (const c of courses) {
    const done = new Set(progress[c.id] || []);
    const nodes = c.lessons.map((l, i) => {
      const isDone = done.has(l.id);
      // A lesson unlocks when the previous one is cleared (first is always open).
      const prevDone = i === 0 || done.has(c.lessons[i - 1].id);
      const cls = isDone ? 'done' : (prevDone ? '' : 'locked');
      const icon = isDone ? '⭐' : (prevDone ? '▶' : '🔒');
      const onclick = prevDone ? `onclick="startLesson('${c.id}','${l.id}')"` : '';
      return `<div class="node ${cls}" ${onclick}>
                <div class="bubble">${icon}</div>
                <div class="label">${esc(l.title)}<br>+${l.xp}XP</div>
              </div>`;
    }).join('');
    wrap.appendChild(el(`
      <div class="course">
        <div class="course-head">
          <div class="course-icon">${esc(c.icon)}</div>
          <div>
            <h2>${esc(c.title)}</h2>
            <div class="meta">${esc(c.authors)} · ${esc(c.field)}</div>
          </div>
        </div>
        <div class="course-desc">${esc(c.description)}</div>
        <div class="lessons">${nodes}</div>
      </div>`));
  }
  $('#app').innerHTML = '';
  $('#app').appendChild(wrap);
}

// ---- lesson / quiz -------------------------------------------------------
let quiz = null;

async function startLesson(courseId, lessonId) {
  if (App.user.hearts <= 0) { toast('하트가 없어요 ❤️ 잠시 후 다시 시도하세요'); return; }
  const { lesson } = await api(`/lesson?course=${encodeURIComponent(courseId)}&lesson=${encodeURIComponent(lessonId)}`);
  quiz = { courseId, lessonId, lesson, idx: 0, answers: [], correct: 0, intro: true };
  renderQuiz();
}

function renderQuiz() {
  const l = quiz.lesson;
  const total = l.questions.length;

  if (quiz.intro) {
    $('#app').innerHTML = '';
    $('#app').appendChild(el(`
      <div class="lesson-wrap">
        <h2 class="section">${esc(l.title)}</h2>
        <div class="summary-box"><h3>📝 요약</h3>${esc(l.summary)}</div>
        <div class="summary-box" style="background:#fff7e6;border-left-color:var(--gold)">
          <h3 style="color:#c79100">💡 더 알아보기</h3>${esc(l.explanation)}</div>
        <div class="lesson-foot"><button class="btn-primary" onclick="quiz.intro=false;renderQuiz()">퀴즈 시작 →</button></div>
      </div>`));
    return;
  }

  const q = l.questions[quiz.idx];
  const pct = Math.round((quiz.idx / total) * 100);
  $('#app').innerHTML = '';
  const view = el(`
    <div class="lesson-wrap">
      <div class="progress"><div style="width:${pct}%"></div></div>
      <div class="q-text">${esc(q.q)}</div>
      <div class="options" id="opts"></div>
      <div class="feedback hidden" id="fb"></div>
      <div class="lesson-foot"><button class="btn-primary" id="next" disabled>확인</button></div>
    </div>`);
  $('#app').appendChild(view);

  const opts = view.querySelector('#opts');
  let chosen = null, locked = false;
  q.options.forEach((text, i) => {
    const b = el(`<button class="opt">${esc(text)}</button>`);
    b.onclick = () => {
      if (locked) return;
      chosen = i;
      opts.querySelectorAll('.opt').forEach((o) => o.classList.remove('sel'));
      b.classList.add('sel');
      view.querySelector('#next').disabled = false;
    };
    opts.appendChild(b);
  });

  view.querySelector('#next').onclick = () => {
    if (chosen === null) return;
    if (!locked) {
      // First press: lock in the answer and reveal feedback.
      locked = true;
      const correct = chosen === q.answer;
      quiz.answers[quiz.idx] = chosen;
      if (correct) quiz.correct++;
      const buttons = opts.querySelectorAll('.opt');
      buttons.forEach((o, i) => {
        o.disabled = true;
        if (i === q.answer) o.classList.add('correct');
        else if (i === chosen) o.classList.add('wrong');
      });
      const fb = view.querySelector('#fb');
      fb.classList.remove('hidden');
      fb.classList.add(correct ? 'ok' : 'no');
      fb.innerHTML = (correct ? '✅ 정답! ' : '❌ 오답. ') + esc(q.explain);
      view.querySelector('#next').textContent = quiz.idx + 1 < total ? '계속' : '레슨 완료';
    } else {
      // Second press: advance.
      quiz.idx++;
      if (quiz.idx < total) renderQuiz();
      else finishLesson();
    }
  };
}

async function finishLesson() {
  try {
    const data = await api('/lesson/complete', {
      method: 'POST',
      body: JSON.stringify({ course: quiz.courseId, lesson: quiz.lessonId, answers: quiz.answers }),
    });
    setStats(data.user);
    renderResult(data);
  } catch (e) {
    toast(e.message);
    if (e.message.includes('하트')) renderCourses();
  }
}

function renderResult(r) {
  const perfect = r.correct === r.total;
  $('#app').innerHTML = '';
  $('#app').appendChild(el(`
    <div class="result">
      <div class="big">${perfect ? '🏆' : (r.passed ? '🎉' : '😵')}</div>
      <h2>${perfect ? '완벽해요!' : (r.passed ? '레슨 완료!' : '하트를 다 썼어요')}</h2>
      <div class="reward">
        <div class="r">정답<b>${r.correct}/${r.total}</b></div>
        <div class="r">획득 XP<b>+${r.xpEarned}</b></div>
        <div class="r">연속<b>🔥${r.user.streak}</b></div>
      </div>
      <button class="btn-primary" onclick="renderCourses()">코스로 돌아가기</button>
    </div>`));
  if (r.firstClear) toast(`+${r.xpEarned} XP 획득! ⭐`);
}

// ---- leaderboard ---------------------------------------------------------
async function renderBoard() {
  const { leaderboard } = await api('/leaderboard');
  const rows = leaderboard.map((u, i) => `
    <div class="row ${u.username === App.user.username ? 'me' : ''} ${i === 0 ? 'top1' : ''}">
      <div class="rank">${i === 0 ? '🥇' : i === 1 ? '🥈' : i === 2 ? '🥉' : '#' + (i + 1)}</div>
      <div class="name">${esc(u.username)}</div>
      <div class="pts">🔥${u.streak} · ⭐${u.xp}</div>
    </div>`).join('') || '<div class="row">아직 순위가 없어요</div>';
  $('#app').innerHTML = '';
  $('#app').appendChild(el(`<div class="board"><h2>🏆 리더보드</h2>${rows}</div>`));
}

// ---- boot ----------------------------------------------------------------
(async function boot() {
  if (!App.token) return renderAuth();
  try {
    const me = await api('/me');
    setStats(me.user);
    enterApp();
  } catch {
    localStorage.removeItem('papero_token');
    App.token = '';
    renderAuth();
  }
})();
