'use strict';
// Two full-screen modes over the art library: Quick review shows one pending subject at a time and moves on after
// each decision. Animation theatre plays every clip of one creature at once, original beside generated.
(() => {
  const catalog = window.MM6_CATALOG, config = window.MM6_REVIEW;
  if (!catalog) return;
  const frames = catalog.frames;
  const SECTION_ORDER = ['enemies', 'npcs', 'objects', 'textures'];
  const SECTION_LABELS = {enemies: 'Enemies', npcs: 'People', objects: 'Objects & effects', textures: 'Textures'};
  const REDO_CHIPS = ['Facing direction changed', 'Lost detail or parts', 'Wrong colours', 'Shape or pose changed',
                      'Added things that are not in the original'];
  const groups = catalog.groups.slice().sort((a, b) =>
    SECTION_ORDER.indexOf(a.section) - SECTION_ORDER.indexOf(b.section));
  const el = (tag, className, text) => {
    const e = document.createElement(tag);
    if (className) e.className = className;
    if (text !== undefined) e.textContent = text;
    return e;
  };
  let snapshot = null, busy = false, mode = null, timer = null, tick = 0;

  async function api(path, body) {
    const response = await fetch(config.apiBase + path, {
      method: body ? 'POST' : 'GET',
      headers: {'X-Review-Token': config.token, ...(body ? {'Content-Type': 'application/json'} : {})},
      ...(body ? {body: JSON.stringify(body)} : {})});
    const data = await response.json();
    if (!response.ok) throw new Error(data.error || 'The decision could not be saved.');
    return data;
  }
  async function loadState() {
    if (!config) return null;
    snapshot = await api('/state');
    return snapshot;
  }
  const unitsFor = group => Object.values(snapshot?.units || {}).filter(u => u.groupId === group.id);
  const reviewable = group => {
    const units = unitsFor(group);
    return units.length > 0 && units.every(u => u.missing.length === 0);
  };
  // An approval still counts after its frames changed, because the board's own gate asks for a current approval
  // before release anyway.
  const unitApproved = u => u.decision === 'approved' || (u.stale && u.previous === 'approved');
  const approved = g => unitsFor(g).length > 0 && unitsFor(g).every(unitApproved);
  const openUnits = g => unitsFor(g).filter(u => !unitApproved(u));
  const isPending = group => reviewable(group) && !approved(group) &&
    unitsFor(group).some(u => u.decision === 'pending' || u.stale);
  const decisionText = group => {
    const units = unitsFor(group);
    if (!units.length) return 'No saved decision';
    if (units.some(u => u.stale)) return 'Changed since your decision';
    if (units.some(u => u.decision === 'rejected')) return 'Redo requested';
    if (units.every(u => u.decision === 'approved' && !u.stale)) return 'Approved';
    return 'Pending';
  };

  async function decide(group, action, note, chosen = unitsFor(group)) {
    if (!config) throw new Error('Open the board with Open Review Board.command to save decisions.');
    if (busy) return false;
    busy = true;
    try {
      const units = chosen.filter(u => u.missing.length === 0);
      await api('/decisions', {action, note: note || '', unitIds: units.map(u => u.id),
                               fingerprints: Object.fromEntries(units.map(u => [u.id, u.fingerprint])),
                               expectedStateRevision: snapshot.revision, requestId: crypto.randomUUID()});
      await loadState();
      window.dispatchEvent(new Event('mm6:reviews-updated'));
      return true;
    } finally {
      busy = false;
    }
  }

  // Every frame of a group in clip order, so a creature plays all its actions and directions in turn.
  function playlist(group, clipId) {
    const clips = group.clips.filter(c => c.frames.length);
    if (clipId && clipId !== 'all') return clips.filter(c => c.id === clipId);
    return clips.length ? clips : [{id: 'all', label: group.title, frames: group.frames}];
  }
  function preload(ids, size) {
    ids.slice(0, 400).forEach(id => ['original', 'generated'].forEach(k => {
      const media = frames[id]?.[k];
      if (media) new Image().src = media[size];
    }));
  }
  function setMedia(img, frame, which, size) {
    const media = frame?.[which];
    img.hidden = !media;
    if (media && img.getAttribute('src') !== media[size]) img.src = media[size];
  }
  function startTimer(step) {
    clearInterval(timer);
    timer = setInterval(() => { tick += 1; step(); }, 1000 / Number(overlay.querySelector('.qr-fps').value));
  }

  const overlay = el('div', 'qr-overlay');
  overlay.hidden = true;
  document.body.append(overlay);

  function close() {
    clearInterval(timer);
    timer = null;
    overlay.hidden = true;
    overlay.replaceChildren();
    mode = null;
    document.body.classList.remove('qr-open');
  }
  function shell(title) {
    overlay.replaceChildren();
    overlay.hidden = false;
    document.body.classList.add('qr-open');
    const bar = el('header', 'qr-bar');
    const heading = el('h2', '', title);
    const fps = el('select', 'qr-fps');
    for (const n of [4, 6, 8, 12]) {
      const o = el('option', '', `${n} fps`);
      o.value = n;
      fps.append(o);
    }
    fps.value = '8';
    const closeButton = el('button', 'qr-close', 'Close (Esc)');
    closeButton.type = 'button';
    closeButton.addEventListener('click', close);
    const fpsLabel = el('label', 'qr-field', 'Speed ');
    fpsLabel.append(fps);
    bar.append(heading, el('div', 'qr-spacer'), fpsLabel, closeButton);
    const body = el('div', 'qr-body');
    const status = el('p', 'qr-status');
    overlay.append(bar, body, status);
    return {bar, body, status, fps};
  }
  function setStatus(view, text, error) {
    view.status.textContent = text;
    view.status.classList.toggle('qr-error', Boolean(error));
  }

  // Quick review: the next pending subject, Approve or Redo, then on to the next one.
  async function quickReview() {
    mode = 'quick';
    const view = shell('Quick review');
    const sectionSelect = el('select', 'qr-section');
    const sectionLabel = el('label', 'qr-field', 'Showing ');
    sectionLabel.append(sectionSelect);
    view.bar.insertBefore(sectionLabel, view.bar.children[1]);
    const counter = el('span', 'qr-counter');
    view.bar.insertBefore(counter, view.bar.children[2]);
    const title = el('h3', 'qr-title'), clipLabel = el('p', 'qr-clip');
    const stage = el('div', 'qr-stage');
    const panes = ['original', 'generated'].map(which => {
      const pane = el('figure', 'qr-pane artwork-stage');
      const img = el('img');
      pane.append(el('figcaption', '', which === 'original' ? 'ORIGINAL' : 'GENERATED'), img);
      stage.append(pane);
      return img;
    });
    const actions = el('div', 'qr-actions');
    const button = (label, cls, handler) => {
      const b = el('button', cls, label);
      b.type = 'button';
      b.addEventListener('click', handler);
      actions.append(b);
      return b;
    };
    const redoPanel = el('div', 'qr-redo');
    redoPanel.hidden = true;
    const note = el('input', 'qr-note');
    note.type = 'text';
    note.maxLength = 4000;
    note.placeholder = 'Type what the redo should fix and press Enter, or press 1 to 5 for a reason below. Esc cancels';
    const chips = el('div', 'qr-chips');
    REDO_CHIPS.forEach((text, i) => {
      const chip = el('button', 'qr-chip', `${i + 1}. ${text}`);
      chip.type = 'button';
      chip.addEventListener('click', () => submitRedo(text));
      chips.append(chip);
    });
    redoPanel.append(note, chips);
    view.body.append(title, clipLabel, stage, actions, redoPanel);

    let queue = [], index = 0, history = [], current = null, list = [], position = 0;
    const back = button('← Back', 'qr-secondary', () => go(history.pop(), false));
    const skip = button('Skip (S)', 'qr-secondary', () => go(nextIndex(index + 1)));
    const redo = button('Redo (R)', 'qr-redo-button', openRedo);
    const approve = button('Approve (A)', 'qr-approve', () => act('approve'));

    function buildQueue() {
      const section = sectionSelect.value;
      queue = groups.filter(g => (!section || g.section === section) && isPending(g));
      counter.textContent = `${queue.length.toLocaleString()} pending`;
    }
    function nextIndex(from) { return Math.min(from, Math.max(0, queue.length - 1)); }
    function show() {
      current = queue[index];
      redoPanel.hidden = true;
      if (!current) {
        title.textContent = 'Nothing left to review here';
        clipLabel.textContent = '';
        panes.forEach(img => { img.hidden = true; });
        [skip, redo, approve].forEach(b => { b.disabled = true; });
        return;
      }
      [skip, redo, approve].forEach(b => { b.disabled = busy || !config; });
      back.disabled = history.length === 0;
      title.textContent = `${current.title} · ${SECTION_LABELS[current.section] || current.section}`;
      const open = new Set(openUnits(current).flatMap(u => u.assetIds));  // Approved upscales need no second look.
      list = playlist(current).flatMap(c => c.frames.filter(id => open.has(id)).map(id => ({id, clip: c.label})));
      position = 0;
      preload(list.map(f => f.id), 'preview');
      draw();
      if (list.length > 1) startTimer(() => { position = (position + 1) % list.length; draw(); });
      else clearInterval(timer);
    }
    function draw() {
      const item = list[position];
      if (!item) return;
      panes.forEach((img, i) => setMedia(img, frames[item.id], i ? 'generated' : 'original', 'preview'));
      clipLabel.textContent = list.length > 1
        ? `${item.clip} · frame ${position + 1} of ${list.length} · ${frames[item.id].name}`
        : frames[item.id].name;
    }
    function go(target, remember = true) {
      if (target === undefined || target === null) return;
      if (remember && current) history.push(index);
      index = nextIndex(target);
      show();
    }
    async function act(action, text) {
      if (!current || busy) return;
      const decided = current;
      setStatus(view, action === 'approve' ? `Saving approval for ${decided.title}…` : `Saving redo for ${decided.title}…`);
      [skip, redo, approve].forEach(b => { b.disabled = true; });
      try {
        await decide(decided, action === 'redo' ? 'reject' : action, text, openUnits(decided));
        setStatus(view, action === 'approve' ? `Approved ${decided.title}.` : `Redo queued for ${decided.title}: ${text}`);
        history.push(index);
        buildQueue();
        index = nextIndex(index);
        show();
      } catch (error) {
        setStatus(view, `${decided.title}: ${error.message} Nothing was saved.`, true);
        await loadState().catch(() => {});
        show();
      }
    }
    function openRedo() {
      if (!current || busy || !config) return;
      redoPanel.hidden = false;
      note.value = '';
      note.focus();
    }
    function submitRedo(text) {
      const value = (text || note.value).trim();
      if (!value) { note.focus(); return; }
      redoPanel.hidden = true;
      act('redo', value);
    }
    note.addEventListener('keydown', event => {
      if (event.key === 'Enter') { event.preventDefault(); submitRedo(); }
      if (!note.value && /^[1-5]$/.test(event.key)) { event.preventDefault(); submitRedo(REDO_CHIPS[Number(event.key) - 1]); }
      if (event.key === 'Escape') { event.preventDefault(); event.stopPropagation(); redoPanel.hidden = true; }
      event.stopPropagation();
    });
    overlay.onkeydown = event => {
      if (mode !== 'quick' || ['INPUT', 'SELECT', 'TEXTAREA'].includes(event.target.tagName)) return;
      const key = event.key.toLowerCase();
      if (!redoPanel.hidden && /^[1-5]$/.test(key)) { submitRedo(REDO_CHIPS[Number(key) - 1]); return; }
      if (key === 'a') act('approve');
      else if (key === 'r') { event.preventDefault(); openRedo(); }
      else if (key === 's' || key === 'arrowright') go(nextIndex(index + 1));
      else if (key === 'arrowleft') go(history.pop(), false);
    };
    view.fps.addEventListener('change', () => { if (list.length > 1) startTimer(() => { position = (position + 1) % list.length; draw(); }); });
    sectionSelect.addEventListener('change', () => { history = []; index = 0; buildQueue(); show(); });

    if (!config) setStatus(view, 'Read-only: double-click Open Review Board.command to save decisions.', true);
    try { await loadState(); } catch (error) { setStatus(view, `Review service offline: ${error.message}`, true); }
    const options = [['', 'All sections']].concat(SECTION_ORDER.map(s => [s, SECTION_LABELS[s]]));
    for (const [value, label] of options) {
      const pending = groups.filter(g => (!value || g.section === value) && isPending(g)).length;
      const o = el('option', '', `${label} (${pending.toLocaleString()})`);
      o.value = value;
      sectionSelect.append(o);
    }
    buildQueue();
    show();
    overlay.tabIndex = -1;
    overlay.focus();
  }

  // Animation theatre: every clip of one creature playing together, original beside generated.
  async function theatre(startGroupId) {
    mode = 'theatre';
    const view = shell('Animation theatre');
    const everyCreature = groups.filter(g => (g.section === 'enemies' || g.section === 'npcs') && g.frames.length > 1);
    const picker = el('select', 'qr-picker');
    const hideApproved = el('input');
    hideApproved.type = 'checkbox';
    hideApproved.checked = true;
    let creatures = everyCreature;
    function refresh() {
      const current = creatures[at];
      creatures = hideApproved.checked ? everyCreature.filter(g => !approved(g)) : everyCreature;
      picker.replaceChildren(...creatures.map((g, i) => {
        const o = el('option', '', `${g.title} (${g.frames.length} frames)`);
        o.value = i;
        return o;
      }));
      const kept = creatures.indexOf(current);
      at = kept >= 0 ? kept : Math.min(at, Math.max(0, creatures.length - 1));
    }
    const layout = el('select', 'qr-layout');
    for (const [value, label] of [['pair', 'Original beside generated'], ['generated', 'Generated only'],
                                  ['original', 'Original only']]) {
      const o = el('option', '', label);
      o.value = value;
      layout.append(o);
    }
    const pickLabel = el('label', 'qr-field', 'Creature ');
    pickLabel.append(picker);
    const layoutLabel = el('label', 'qr-field', 'Show ');
    layoutLabel.append(layout);
    view.bar.insertBefore(layoutLabel, view.bar.children[1]);
    view.bar.insertBefore(pickLabel, view.bar.children[1]);
    const hideLabel = el('label', 'qr-field');
    hideLabel.append(hideApproved, 'Hide approved');
    view.bar.insertBefore(hideLabel, view.bar.children[1]);
    const nav = el('div', 'qr-actions');
    const mk = (label, cls, handler) => {
      const b = el('button', cls, label);
      b.type = 'button';
      b.addEventListener('click', handler);
      nav.append(b);
      return b;
    };
    const decision = el('span', 'qr-decision');
    mk('← Previous', 'qr-secondary', () => move(-1));
    mk('Next →', 'qr-secondary', () => move(1));
    nav.append(decision);
    const redo = mk('Redo (R)', 'qr-redo-button', () => {
      const text = window.prompt(`What should the redo of ${creatures[at].title} fix?`);
      if (text && text.trim()) act('reject', text.trim());
    });
    const approve = mk('Approve (A)', 'qr-approve', () => act('approve'));
    const grid = el('div', 'qr-grid');
    view.body.append(nav, grid);
    let at = Math.max(0, creatures.findIndex(g => g.id === startGroupId)), cells = [];

    function show() {
      const group = creatures[at];
      if (!group) {
        grid.replaceChildren(el('p', 'qr-empty', 'Every creature here is approved. Untick Hide approved to watch them again.'));
        decision.textContent = '';
        redo.disabled = approve.disabled = true;
        return;
      }
      picker.value = at;
      decision.textContent = config ? decisionText(group) : 'Read-only';
      redo.disabled = approve.disabled = !config || !reviewable(group);
      const clips = playlist(group);
      preload(clips.flatMap(c => c.frames), 'thumb');
      grid.className = `qr-grid qr-show-${layout.value}`;
      cells = clips.map(clip => {
        const cell = el('figure', 'qr-cell');
        const pair = el('div', 'qr-cell-pair');
        const imgs = ['original', 'generated'].map(which => {
          const box = el('div', `qr-cell-stage artwork-stage qr-${which}`);
          const img = el('img');
          box.append(img);
          pair.append(box);
          return img;
        });
        cell.append(pair, el('figcaption', '', `${clip.label} · ${clip.frames.length}`));
        return {clip, imgs};
      });
      grid.replaceChildren(...cells.map(c => c.imgs[0].closest('.qr-cell')));
      tick = 0;
      draw();
      startTimer(draw);
    }
    function draw() {
      for (const {clip, imgs} of cells) {
        const frame = frames[clip.frames[tick % clip.frames.length]];
        setMedia(imgs[0], frame, 'original', 'thumb');
        setMedia(imgs[1], frame, 'generated', 'thumb');
      }
    }
    function move(delta) {
      if (creatures.length) at = (at + delta + creatures.length) % creatures.length;
      show();
    }
    async function act(action, text) {
      const group = creatures[at];
      setStatus(view, `Saving ${action === 'approve' ? 'approval' : 'redo'} for ${group.title}…`);
      try {
        await decide(group, action, text);
        setStatus(view, action === 'approve' ? `Approved ${group.title}.` : `Redo queued for ${group.title}: ${text}`);
        const before = creatures.length;
        refresh();
        if (creatures.length < before) show();  // The approved creature left the list and the next one took its place.
        else move(1);
      } catch (error) {
        setStatus(view, `${group.title}: ${error.message} Nothing was saved.`, true);
        await loadState().catch(() => {});
        show();
      }
    }
    picker.addEventListener('change', () => { at = Number(picker.value); show(); });
    hideApproved.addEventListener('change', () => { refresh(); show(); });
    layout.addEventListener('change', () => { grid.className = `qr-grid qr-show-${layout.value}`; });
    view.fps.addEventListener('change', () => startTimer(draw));
    overlay.onkeydown = event => {
      if (mode !== 'theatre' || ['INPUT', 'SELECT', 'TEXTAREA'].includes(event.target.tagName)) return;
      const key = event.key.toLowerCase();
      if (key === 'arrowright') move(1);
      else if (key === 'arrowleft') move(-1);
      else if (key === 'a' && !approve.disabled) act('approve');
      else if (key === 'r' && !redo.disabled) redo.click();
    };
    if (!config) setStatus(view, 'Read-only: double-click Open Review Board.command to save decisions.', true);
    try { await loadState(); } catch (error) { setStatus(view, `Review service offline: ${error.message}`, true); }
    refresh();
    if (startGroupId) at = Math.max(0, creatures.findIndex(g => g.id === startGroupId));
    show();
    overlay.tabIndex = -1;
    overlay.focus();
  }

  document.addEventListener('keydown', event => {
    if (mode && event.key === 'Escape' && event.target.tagName !== 'INPUT') close();
  });
  const launch = el('div', 'qr-launch');
  for (const [label, handler] of [['⚡ Quick review', () => quickReview()], ['▶ Animation theatre', () => theatre()]]) {
    const b = el('button', 'qr-launch-button', label);
    b.type = 'button';
    b.addEventListener('click', handler);
    launch.append(b);
  }
  document.querySelector('.sidebar-caption')?.after(launch);
  window.MM6_QUICK_REVIEW = {quickReview, theatre, close};
})();
