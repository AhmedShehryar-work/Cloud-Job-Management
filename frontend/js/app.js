/* ==========================================================================
   CloudFlow — dashboard behaviour.
   All scheduling, queueing, heap ordering, registry lookups and history are
   performed by the C++ backend; this file only renders what the API returns.
   ========================================================================== */
(() => {
  'use strict';

  const VIEW_META = {
    dashboard: {
      title: 'Dashboard',
      subtitle: 'Live state of the simulated cloud scheduler',
    },
    submit: {
      title: 'Submit Job',
      subtitle: 'Register a new job into the incoming FIFO queue',
    },
    queue: {
      title: 'Incoming Queue',
      subtitle: 'Circular FIFO buffer — jobs wait here before scheduling',
    },
    scheduler: {
      title: 'Priority Scheduler',
      subtitle: 'Max heap ordering — highest priority, earliest submission first',
    },
    workers: {
      title: 'Workers',
      subtitle: 'Three simulated execution slots',
    },
    registry: {
      title: 'Job Registry',
      subtitle: 'Hash table with separate chaining — the single owner of every job',
    },
    history: {
      title: 'Job History',
      subtitle: 'Singly linked list of completed and failed jobs',
    },
  };

  const SAMPLE_JOBS = [
    { jobID: 'J101', userID: 'user-1', description: 'Image Processing', priority: 3, executionTime: 3 },
    { jobID: 'J102', userID: 'user-2', description: 'Database Backup', priority: 9, executionTime: 2 },
    { jobID: 'J103', userID: 'user-3', description: 'Video Rendering', priority: 5, executionTime: 4 },
    { jobID: 'J104', userID: 'user-4', description: 'AI Inference', priority: 10, executionTime: 1 },
  ];

  const POLL_INTERVAL_MS = 3000;
  const NODE_WIDTH = 100;
  const LEVEL_HEIGHT = 96;
  const NODE_HEIGHT = 58;

  const state = {
    view: 'dashboard',
    dashboard: null,
    queue: null,
    scheduler: null,
    workers: null,
    registry: null,
    history: null,
    online: false,
    loading: false,
    pendingRefresh: false,
    autoRefresh: true,
    pollTimer: null,
  };

  const $ = (id) => document.getElementById(id);

  /* ------------------------------ utilities ------------------------------ */

  const escapeHtml = (value) =>
    String(value === null || value === undefined ? '' : value).replace(/[&<>"']/g, (ch) => ({
      '&': '&amp;',
      '<': '&lt;',
      '>': '&gt;',
      '"': '&quot;',
      "'": '&#39;',
    }[ch]));

  const num = (value) => Number(value || 0);
  const fmt = (value) => num(value).toLocaleString();

  function statusBadge(status) {
    const safe = String(status || 'UNKNOWN');
    return `<span class="badge status-${safe.toLowerCase()}">${escapeHtml(safe)}</span>`;
  }

  function priorityPill(priority) {
    const value = num(priority);
    return `<span class="priority-pill p${value}">${value}</span>`;
  }

  function isTypingInside(container) {
    return Boolean(container) && container.contains(document.activeElement) &&
      ['INPUT', 'TEXTAREA', 'SELECT'].includes(document.activeElement.tagName);
  }

  function emptyState(id, isEmpty) {
    const node = $(id);
    if (node) node.classList.toggle('show', isEmpty);
  }

  function toast(title, message, type = 'info', timeout = 4200) {
    const stack = $('toast-stack');
    if (!stack) return;
    const node = document.createElement('div');
    node.className = `toast ${type}`;
    node.innerHTML = `
      <div class="toast-body">
        <span class="toast-title">${escapeHtml(title)}</span>
        <span class="toast-msg">${escapeHtml(message)}</span>
      </div>`;
    stack.appendChild(node);
    const remove = () => {
      node.classList.add('leaving');
      setTimeout(() => node.remove(), 220);
    };
    const timer = setTimeout(remove, timeout);
    node.addEventListener('click', () => {
      clearTimeout(timer);
      remove();
    });
  }

  const notifyError = (error, fallbackTitle = 'Request failed') => {
    toast(fallbackTitle, error && error.message ? error.message : 'Unexpected error.', 'error');
  };

  /* ------------------------------- loading ------------------------------- */

  async function fetchAll() {
    const [dashboard, queue, scheduler, workers, registry, history] = await Promise.all([
      API.dashboard(),
      API.queue(),
      API.scheduler(),
      API.workers(),
      API.listJobs(),
      API.history(),
    ]);
    state.dashboard = dashboard;
    state.queue = queue;
    state.scheduler = scheduler;
    state.workers = workers;
    state.registry = registry;
    state.history = history;
  }

  async function refresh({ silent = false } = {}) {
    if (state.loading) {
      // A mutation finished while a poll was in flight: reload right after it.
      state.pendingRefresh = true;
      return;
    }
    state.loading = true;
    try {
      await fetchAll();
      state.online = true;
      render();
    } catch (error) {
      state.online = false;
      renderServerState();
      if (!silent) notifyError(error, 'Could not load CloudFlow state');
    } finally {
      state.loading = false;
      if (state.pendingRefresh) {
        state.pendingRefresh = false;
        await refresh({ silent: true });
      }
    }
  }

  function schedulePoll() {
    clearTimeout(state.pollTimer);
    state.pollTimer = setTimeout(async () => {
      if (state.autoRefresh && document.visibilityState === 'visible') {
        await refresh({ silent: true });
      }
      schedulePoll();
    }, POLL_INTERVAL_MS);
  }

  /* ------------------------------- rendering ----------------------------- */

  function render() {
    renderServerState();
    renderBadges();
    renderDashboard(state.dashboard);
    renderQueue(state.queue);
    renderScheduler(state.scheduler);
    renderWorkers(state.workers);
    renderRegistry();
    renderHistory(state.history);
  }

  function renderServerState() {
    const wrap = $('server-state');
    const label = $('server-label');
    if (!wrap || !label) return;
    wrap.classList.toggle('online', state.online);
    wrap.classList.toggle('offline', !state.online);
    label.textContent = state.online ? 'backend connected' : 'backend unreachable';
    const live = $('live-pill');
    if (live) {
      live.classList.toggle('paused', !state.autoRefresh);
      live.innerHTML = `<span class="dot"></span>${state.autoRefresh ? 'live' : 'paused'}`;
    }
  }

  function renderBadges() {
    const set = (id, value) => {
      const node = $(id);
      if (node) node.textContent = value;
    };
    set('nav-badge-queue', state.queue ? state.queue.size : 0);
    set('nav-badge-scheduler', state.scheduler ? state.scheduler.size : 0);
    set('nav-badge-workers', state.workers ? state.workers.busy : 0);
    set('nav-badge-history', state.history ? state.history.size : 0);
  }

  function renderDashboard(data) {
    if (!data) return;
    const totals = data.totals || {};
    const registry = data.registry || {};
    const workers = data.workers || { list: [] };

    const setText = (id, value) => {
      const node = $(id);
      if (node) node.textContent = value;
    };

    setText('stat-total', fmt(totals.total));
    setText('stat-incoming', fmt(totals.incoming));
    setText('stat-scheduled', fmt(totals.scheduled));
    setText('stat-running', fmt(totals.running));
    setText('stat-completed', fmt(totals.completed));
    setText('stat-failed', fmt(totals.failed));

    setText('stat-total-meta', `${fmt(registry.buckets)} buckets · load ${num(registry.loadFactor).toFixed(2)}`);
    setText('stat-incoming-meta', `capacity ${fmt(data.queueCapacity)} slots`);
    setText('stat-scheduled-meta', `${fmt(data.heapSize)} nodes in heap`);
    setText('stat-running-meta', `${fmt(workers.available)} of ${fmt(workers.total)} workers idle`);
    setText('pipeline-tick', `tick ${fmt(data.tick)}`);
    setText('workers-summary', `${fmt(workers.available)} / ${fmt(workers.total)} available`);
    setText('active-count', `${fmt(totals.running)} running`);

    // pipeline
    const pipeline = data.pipeline || [];
    const maxStage = Math.max(1, ...pipeline.map((stage) => num(stage.count)));
    $('pipeline').innerHTML = pipeline
      .map(
        (stage) => `
        <div class="pipe-stage" data-stage="${escapeHtml(stage.stage)}">
          <span class="pipe-label">${escapeHtml(stage.stage)}</span>
          <strong class="pipe-count">${fmt(stage.count)}</strong>
          <span class="pipe-bar"><span style="width:${Math.round((num(stage.count) / maxStage) * 100)}%"></span></span>
        </div>`
      )
      .join('');

    // priority distribution
    const distribution = data.priorityDistribution || [];
    const maxPriority = Math.max(1, num(data.priorityDistributionMax) || 1);
    $('priority-chart').innerHTML = distribution
      .map(
        (row) => `
        <div class="prow${num(row.priority) >= 8 ? ' hot' : ''}">
          <span class="prow-label">${escapeHtml(row.priority)}</span>
          <span class="prow-track"><span style="width:${Math.round((num(row.count) / maxPriority) * 100)}%"></span></span>
          <span class="prow-count">${fmt(row.count)}</span>
        </div>`
      )
      .join('');

    // worker availability
    $('worker-mini').innerHTML = (workers.list || [])
      .map((worker) => {
        const job = worker.job;
        return `
          <div class="wmini">
            <span class="wmini-id">${escapeHtml(worker.workerID)}</span>
            ${job ? statusBadge('RUNNING') : '<span class="badge status-completed">IDLE</span>'}
            <span class="wmini-job">${
              job
                ? `<strong>${escapeHtml(job.jobID)}</strong> · ${escapeHtml(job.description)} · p${escapeHtml(job.priority)} · ${fmt(job.remainingTime)}/${fmt(job.executionTime)} ticks left`
                : 'No job assigned'
            }</span>
          </div>`;
      })
      .join('');

    // registry stats
    const stats = [
      ['Buckets', fmt(registry.buckets)],
      ['Jobs stored', fmt(registry.jobs)],
      ['Collisions', fmt(registry.collisions)],
      ['Load factor', num(registry.loadFactor).toFixed(2)],
      ['History nodes', fmt(data.historySize)],
      ['Ticks run', fmt(data.tick)],
    ];
    $('registry-stats').innerHTML = stats
      .map(([label, value]) => `<div><dt>${label}</dt><dd>${value}</dd></div>`)
      .join('');

    // active execution
    const activity = data.activity || [];
    $('active-list').innerHTML = activity.length
      ? activity
          .map((entry) => {
            const job = entry.job || {};
            return `
              <div class="active-item">
                <div class="active-head">
                  <strong>${escapeHtml(job.jobID)}</strong>
                  ${statusBadge(job.status)}
                  ${priorityPill(job.priority)}
                  <span>on ${escapeHtml(entry.workerID)}</span>
                  <span>·</span>
                  <span>${escapeHtml(job.description)}</span>
                </div>
                <div class="progress"><span style="width:${num(job.progress)}%"></span></div>
                <div class="active-meta">
                  <span>${fmt(job.progress)}% complete</span>
                  <span>${fmt(job.remainingTime)} of ${fmt(job.executionTime)} ticks remaining</span>
                </div>
              </div>`;
          })
          .join('')
      : '<div class="empty-state show">No job is executing right now. Schedule one from the priority scheduler.</div>';

    // recent jobs
    const recent = data.recentJobs || [];
    $('recent-body').innerHTML = recent
      .map(
        (job) => `
        <tr>
          <td><span class="job-id">${escapeHtml(job.jobID)}</span><span class="sub">${escapeHtml(job.userID)}</span></td>
          <td><span class="desc">${escapeHtml(job.description)}</span></td>
          <td>${priorityPill(job.priority)}</td>
          <td>${statusBadge(job.status)}</td>
          <td class="nowrap">#${fmt(job.submissionSequence)}</td>
        </tr>`
      )
      .join('');
    emptyState('recent-empty', recent.length === 0);
  }

  function renderQueue(data) {
    const jobs = (data && data.jobs) || [];
    const body = $('queue-body');
    if (!isTypingInside(body)) {
      body.innerHTML = jobs
        .map(
          (job) => `
          <tr>
            <td class="col-pos">${fmt(job.position)}</td>
            <td><span class="job-id">${escapeHtml(job.jobID)}</span><span class="sub">bucket ${fmt(job.hashBucket)}</span></td>
            <td>${escapeHtml(job.userID)}</td>
            <td><span class="desc">${escapeHtml(job.description)}</span></td>
            <td>${priorityPill(job.priority)}</td>
            <td class="nowrap">#${fmt(job.submissionSequence)}</td>
            <td>${statusBadge(job.status)}</td>
          </tr>`
        )
        .join('');
    }
    emptyState('queue-empty', jobs.length === 0);

    if (data) {
      $('queue-meta').textContent = `circular FIFO buffer · ${fmt(data.size)} / ${fmt(data.capacity)} slots`;
      $('queue-display').textContent = data.display || '';
    }

    const transfer = $('transfer-btn');
    transfer.disabled = jobs.length === 0;
    transfer.textContent = jobs.length
      ? `Transfer ${jobs.length} job${jobs.length === 1 ? '' : 's'} to scheduler`
      : 'Transfer to scheduler';
  }

  function renderScheduler(data) {
    if (!data) return;
    const heap = data.heap || [];
    const body = $('heap-body');

    // Never clobber a priority value the user is editing.
    if (!isTypingInside(body)) {
      body.innerHTML = heap
        .map(
          (node) => `
          <tr class="${node.isMax ? 'highlight' : ''}">
            <td class="col-pos">${fmt(node.index)}</td>
            <td>
              <span class="job-id">${escapeHtml(node.jobID)}</span>
              <span class="sub">${escapeHtml(node.description)}</span>
            </td>
            <td>${priorityPill(node.priority)}</td>
            <td class="nowrap">#${fmt(node.submissionSequence)}</td>
            <td>${statusBadge(node.status)}</td>
            <td class="col-actions">
              <span class="inline-update">
                <input class="inline-priority" type="number" min="1" max="10" step="1"
                       value="${num(node.priority)}" data-job="${escapeHtml(node.jobID)}"
                       aria-label="New priority for ${escapeHtml(node.jobID)}" />
                <button class="btn ghost sm" type="button" data-priority="${escapeHtml(node.jobID)}">Save</button>
              </span>
            </td>
          </tr>`
        )
        .join('');
    }

    emptyState('heap-empty', heap.length === 0);
    emptyState('order-empty', (data.order || []).length === 0);

    $('heap-meta').textContent = `max heap · ${fmt(data.size)} job${data.size === 1 ? '' : 's'} · root is ${
      data.max ? data.max.jobID : '—'
    }`;

    $('order-list').innerHTML = (data.order || [])
      .map(
        (job) => `
        <li>
          <span class="rank">${fmt(job.rank)}</span>
          <span><strong>${escapeHtml(job.jobID)}</strong> · <span class="order-desc">${escapeHtml(
            job.description
          )}</span></span>
          ${priorityPill(job.priority)}
        </li>`
      )
      .join('');

    const schedule = $('schedule-btn');
    schedule.disabled = data.size === 0 || data.availableWorkers === 0;
    schedule.title =
      data.size === 0
        ? 'The heap is empty — transfer incoming jobs first'
        : data.availableWorkers === 0
        ? 'All workers are busy'
        : 'Extract the maximum priority job and assign it to a worker';

    renderHeapTree(heap);
  }

  function renderHeapTree(heap) {
    const canvas = $('heap-canvas');
    const nodesLayer = $('heap-nodes');
    const svg = $('heap-edges');
    if (!canvas || !nodesLayer || !svg) return;

    if (!heap || heap.length === 0) {
      canvas.style.display = 'none';
      emptyState('tree-empty', true);
      nodesLayer.innerHTML = '';
      svg.innerHTML = '';
      return;
    }
    canvas.style.display = '';
    emptyState('tree-empty', false);

    const levels = Math.floor(Math.log2(heap.length)) + 1;
    const slotsInDeepest = 2 ** (levels - 1);
    const availableWidth = Math.max(canvas.clientWidth - 24, 320);
    const width = Math.max(availableWidth, slotsInDeepest * NODE_WIDTH);
    const height = levels * LEVEL_HEIGHT + 16;

    canvas.style.height = `${height + 16}px`;
    nodesLayer.style.width = `${width}px`;
    nodesLayer.style.height = `${height}px`;
    nodesLayer.innerHTML = '';
    svg.innerHTML = '';
    svg.style.width = `${width}px`;
    svg.style.height = `${height}px`;

    const positions = heap.map((_, index) => {
      const level = Math.floor(Math.log2(index + 1));
      const firstOfLevel = 2 ** level - 1;
      const slot = index - firstOfLevel;
      const slots = 2 ** level;
      const slotWidth = width / slots;
      return {
        x: slotWidth * (slot + 0.5),
        y: level * LEVEL_HEIGHT + 10,
        level,
      };
    });

    const fragments = [];
    positions.forEach((child, index) => {
      if (index === 0) return;
      const parent = positions[Math.floor((index - 1) / 2)];
      fragments.push(
        `<line x1="${parent.x.toFixed(1)}" y1="${(parent.y + NODE_HEIGHT).toFixed(1)}" x2="${child.x.toFixed(
          1
        )}" y2="${child.y.toFixed(1)}" />`
      );
    });
    svg.innerHTML = fragments.join('');

    nodesLayer.innerHTML = heap
      .map((job, index) => {
        const pos = positions[index];
        const title = `${job.jobID} · priority ${job.priority} · submitted #${job.submissionSequence}`;
        return `<div class="heap-node${index === 0 ? ' root' : ''}" title="${escapeHtml(title)}"
                     style="left:${pos.x.toFixed(1)}px; top:${pos.y.toFixed(1)}px">
                  <span class="hn-id">${escapeHtml(job.jobID)}</span>
                  <span class="hn-prio">priority <b>${num(job.priority)}</b> · #${fmt(job.submissionSequence)}</span>
                </div>`;
      })
      .join('');
  }

  function renderWorkers(data) {
    if (!data) return;
    $('tick-value').textContent = fmt(data.tick);
    const running = (data.workers || []).filter((worker) => worker.busy).length;
    $('tick-btn').disabled = running === 0;

    $('worker-grid').innerHTML = (data.workers || [])
      .map((worker, index) => {
        const job = worker.job;
        if (!job) {
          return `
            <article class="worker-card idle">
              <header>
                <div class="worker-id">
                  <span class="worker-glyph">${escapeHtml(worker.workerID)}</span>
                  <div><strong>Worker ${escapeHtml(worker.workerID)}</strong><small>execution slot ${index + 1}</small></div>
                </div>
                <span class="badge status-completed">AVAILABLE</span>
              </header>
              <div class="worker-body">
                <div class="idle-note">Idle — ready to accept the next scheduled job.</div>
              </div>
            </article>`;
        }
        const progress = num(job.progress);
        return `
          <article class="worker-card busy">
            <header>
              <div class="worker-id">
                <span class="worker-glyph">${escapeHtml(worker.workerID)}</span>
                <div><strong>Worker ${escapeHtml(worker.workerID)}</strong><small>execution slot ${index + 1}</small></div>
              </div>
              ${statusBadge(job.status)}
            </header>
            <div class="worker-body">
              <div class="worker-job">
                <span class="mono">${escapeHtml(job.jobID)}</span>
                <p>${escapeHtml(job.description)}</p>
              </div>
              <dl class="kv compact">
                <div><dt>Priority</dt><dd>${priorityPill(job.priority)}</dd></div>
                <div><dt>Execution</dt><dd>${fmt(job.executionTime)}</dd></div>
                <div><dt>Remaining</dt><dd>${fmt(job.remainingTime)}</dd></div>
              </dl>
              <div class="progress big${num(job.remainingTime) <= 1 ? ' warn' : ''}"><span style="width:${progress}%"></span></div>
              <div class="active-meta"><span>${progress}% complete</span><span>tick ${fmt(data.tick)}</span></div>
              <div class="worker-actions">
                <button class="btn danger sm" type="button" data-fail="${escapeHtml(job.jobID)}">Mark as failed</button>
              </div>
            </div>
          </article>`;
      })
      .join('');
  }

  function renderRegistry() {
    const jobs = (state.registry && state.registry.jobs) || [];
    const body = $('registry-body');
    if (!isTypingInside(body)) {
      body.innerHTML = jobs
        .map(
          (job) => `
          <tr>
            <td><span class="job-id">${escapeHtml(job.jobID)}</span><span class="sub">#${fmt(job.submissionSequence)}</span></td>
            <td>${escapeHtml(job.userID)}</td>
            <td><span class="desc">${escapeHtml(job.description)}</span></td>
            <td>${priorityPill(job.priority)}</td>
            <td class="nowrap">${fmt(job.executionTime)} / ${fmt(job.remainingTime)}</td>
            <td class="nowrap">${fmt(job.hashBucket)}</td>
            <td>${statusBadge(job.status)}</td>
          </tr>`
        )
        .join('');
    }
    emptyState('registry-empty', jobs.length === 0);
    $('registry-count').textContent = `${fmt(jobs.length)} job${jobs.length === 1 ? '' : 's'}`;
  }

  function renderHistory(data) {
    if (!data) return;
    const jobs = data.jobs || [];
    $('history-completed').textContent = fmt(data.completed);
    $('history-failed').textContent = fmt(data.failed);
    $('history-meta').textContent = `singly linked list · ${fmt(data.size)} node(s) · O(1) append`;

    $('history-body').innerHTML = jobs
      .map(
        (job) => `
        <tr class="finished-${String(job.status).toLowerCase()}">
          <td class="col-pos">${fmt(job.position)}</td>
          <td><span class="job-id">${escapeHtml(job.jobID)}</span><span class="sub">${escapeHtml(job.userID)}</span></td>
          <td><span class="desc">${escapeHtml(job.description)}</span></td>
          <td>${priorityPill(job.priority)}</td>
          <td class="nowrap">${fmt(job.executionTime)} ticks</td>
          <td>${statusBadge(job.status)}</td>
        </tr>`
      )
      .join('');
    emptyState('history-empty', jobs.length === 0);
  }

  function renderSearchResult(job, location, hashBucket) {
    const container = $('search-result');
    const loc = location || {};
    const row = (label, value) =>
      `<div><dt>${label}</dt><dd>${value === null || value === undefined || value === '' ? '—' : value}</dd></div>`;
    container.innerHTML = `
      <div class="result-card">
        <div class="result-head">
          <span class="mono">${escapeHtml(job.jobID)}</span>
          ${statusBadge(job.status)}
          ${priorityPill(job.priority)}
          <span class="chip">bucket ${fmt(hashBucket !== undefined ? hashBucket : job.hashBucket)}</span>
          ${loc.heapIndex !== null && loc.heapIndex !== undefined ? `<span class="chip">heap index ${fmt(loc.heapIndex)}</span>` : ''}
          ${loc.workerID ? `<span class="chip">running on ${escapeHtml(loc.workerID)}</span>` : ''}
        </div>
        <p class="muted">${escapeHtml(job.description)}</p>
        <dl class="result-grid">
          ${row('User', escapeHtml(job.userID))}
          ${row('Execution', `${fmt(job.executionTime)} ticks`)}
          ${row('Remaining', `${fmt(job.remainingTime)} ticks`)}
          ${row('Progress', `${fmt(job.progress)}%`)}
          ${row('Submitted', `#${fmt(job.submissionSequence)}`)}
          ${row('Queue position', loc.queuePosition ? fmt(loc.queuePosition) : '—')}
          ${row('Heap index', loc.heapIndex !== null && loc.heapIndex !== undefined ? fmt(loc.heapIndex) : '—')}
          ${row('History position', loc.historyPosition ? fmt(loc.historyPosition) : '—')}
        </dl>
      </div>`;
  }

  /* -------------------------------- actions ------------------------------ */

  function setView(view) {
    if (!VIEW_META[view]) return;
    state.view = view;
    document.querySelectorAll('.nav-item').forEach((item) => {
      item.classList.toggle('active', item.dataset.view === view);
    });
    document.querySelectorAll('.view').forEach((section) => {
      section.classList.toggle('active', section.id === `view-${view}`);
    });
    $('page-title').textContent = VIEW_META[view].title;
    $('page-subtitle').textContent = VIEW_META[view].subtitle;
    if (view === 'scheduler') renderHeapTree((state.scheduler && state.scheduler.heap) || []);
  }

  async function submitJob(event) {
    event.preventDefault();
    const feedback = $('submit-feedback');
    const button = $('submit-btn');
    const payload = {
      jobID: $('job-id').value.trim(),
      userID: $('user-id').value.trim(),
      description: $('description').value.trim(),
      priority: Number($('priority').value),
      executionTime: Number($('execution-time').value),
    };

    feedback.className = 'feedback';
    feedback.textContent = '';
    button.disabled = true;
    button.textContent = 'Submitting…';

    try {
      const data = await API.submitJob(payload);
      feedback.className = 'feedback ok show';
      feedback.textContent = data.message || `Job '${payload.jobID}' submitted.`;
      toast('Job submitted', data.message || `'${payload.jobID}' is waiting in the queue.`, 'success');
      $('job-id').value = '';
      $('description').value = '';
      await refresh();
    } catch (error) {
      feedback.className = 'feedback err show';
      feedback.textContent = error.message;
      notifyError(error, 'Job rejected');
    } finally {
      button.disabled = false;
      button.textContent = 'Submit job';
    }
  }

  async function loadSampleJobs(button) {
    button.disabled = true;
    const original = button.textContent;
    button.textContent = 'Loading…';
    let created = 0;
    const skipped = [];
    for (const sample of SAMPLE_JOBS) {
      try {
        await API.submitJob(sample);
        created += 1;
      } catch (error) {
        skipped.push(`${sample.jobID}: ${error.message}`);
      }
    }
    await refresh();
    button.disabled = false;
    button.textContent = original;

    if (created > 0) {
      toast('Sample jobs loaded', `${created} job(s) submitted through POST /api/jobs.`, 'success');
    }
    if (skipped.length > 0) {
      toast('Some samples were rejected', skipped.join(' · '), 'error', 7000);
    }
  }

  async function transferQueue(button) {
    button.disabled = true;
    try {
      const data = await API.transferQueue();
      toast('Queue transferred', data.message, 'success');
      await refresh();
    } catch (error) {
      notifyError(error, 'Transfer failed');
    } finally {
      renderQueue(state.queue);
    }
  }

  async function scheduleNext(button) {
    button.disabled = true;
    try {
      const data = await API.scheduleNext();
      toast('Job scheduled', data.message, 'success');
      await refresh();
    } catch (error) {
      notifyError(error, 'Scheduling failed');
      await refresh({ silent: true });
    } finally {
      renderScheduler(state.scheduler);
    }
  }

  async function advanceTick(button) {
    button.disabled = true;
    try {
      const data = await API.tick();
      const type = data.completedCount > 0 ? 'success' : 'info';
      toast(`Execution tick ${data.tick}`, data.message, type);
      await refresh();
    } catch (error) {
      notifyError(error, 'Tick failed');
    } finally {
      renderWorkers(state.workers);
    }
  }

  async function failJob(jobID, button) {
    if (button) button.disabled = true;
    try {
      const data = await API.failJob(jobID);
      toast('Job failed', data.message, 'error');
      await refresh();
    } catch (error) {
      notifyError(error, 'Could not fail the job');
      await refresh({ silent: true });
    } finally {
      if (button) button.disabled = false;
    }
  }

  async function updatePriority(jobID, input, button) {
    const priority = Number(input.value);
    button.disabled = true;
    try {
      const data = await API.setPriority(jobID, priority);
      toast('Priority updated', data.message, 'success');
      await refresh();
    } catch (error) {
      notifyError(error, 'Priority update rejected');
      await refresh({ silent: true });
    } finally {
      button.disabled = false;
    }
  }

  async function searchJob(event) {
    if (event) event.preventDefault();
    const input = $('search-input');
    const jobID = input.value.trim();
    const container = $('search-result');
    if (!jobID) {
      container.innerHTML = '';
      return;
    }
    try {
      const data = await API.getJob(jobID);
      renderSearchResult(data.job, data.location, data.hashBucket);
    } catch (error) {
      container.innerHTML = `<div class="result-missing">${escapeHtml(error.message)}</div>`;
      if (error.status !== 404) notifyError(error, 'Search failed');
    }
  }

  /* --------------------------------- events ------------------------------ */

  function bindEvents() {
    $('nav').addEventListener('click', (event) => {
      const button = event.target.closest('.nav-item');
      if (button) setView(button.dataset.view);
    });

    document.querySelectorAll('[data-nav]').forEach((button) => {
      button.addEventListener('click', () => setView(button.dataset.nav));
    });

    $('refresh-btn').addEventListener('click', () => refresh());
    $('live-pill').addEventListener('click', () => {
      state.autoRefresh = !state.autoRefresh;
      renderServerState();
      toast(
        state.autoRefresh ? 'Live updates resumed' : 'Live updates paused',
        state.autoRefresh ? 'The dashboard refreshes every 3 seconds.' : 'Use Refresh to fetch the latest state.',
        'info'
      );
    });

    $('submit-form').addEventListener('submit', submitJob);
    $('priority').addEventListener('input', (event) => {
      $('priority-value').textContent = event.target.value;
    });
    $('reset-btn').addEventListener('click', () => {
      $('submit-form').reset();
      $('priority-value').textContent = $('priority').value;
      const feedback = $('submit-feedback');
      feedback.className = 'feedback';
      feedback.textContent = '';
    });
    $('sample-btn').addEventListener('click', (event) => loadSampleJobs(event.currentTarget));

    $('transfer-btn').addEventListener('click', (event) => transferQueue(event.currentTarget));
    $('schedule-btn').addEventListener('click', (event) => scheduleNext(event.currentTarget));
    $('tick-btn').addEventListener('click', (event) => advanceTick(event.currentTarget));

    $('heap-body').addEventListener('click', (event) => {
      const button = event.target.closest('[data-priority]');
      if (!button) return;
      const row = button.closest('tr');
      const input = row ? row.querySelector('.inline-priority') : null;
      if (input) updatePriority(button.dataset.priority, input, button);
    });

    $('worker-grid').addEventListener('click', (event) => {
      const button = event.target.closest('[data-fail]');
      if (button) failJob(button.dataset.fail, button);
    });

    $('search-form').addEventListener('submit', searchJob);
    $('search-clear').addEventListener('click', () => {
      $('search-input').value = '';
      $('search-result').innerHTML = '';
    });

    // Keyboard shortcut: "r" refreshes when not typing.
    document.addEventListener('keydown', (event) => {
      if (event.key !== 'r' || event.metaKey || event.ctrlKey || event.altKey) return;
      const tag = document.activeElement ? document.activeElement.tagName : '';
      if (tag === 'INPUT' || tag === 'TEXTAREA' || tag === 'SELECT') return;
      refresh();
    });

    let resizeTimer = null;
    window.addEventListener('resize', () => {
      clearTimeout(resizeTimer);
      resizeTimer = setTimeout(() => {
        renderHeapTree((state.scheduler && state.scheduler.heap) || []);
      }, 160);
    });
  }

  document.addEventListener('DOMContentLoaded', async () => {
    bindEvents();
    await refresh({ silent: true });
    schedulePoll();
  });
})();
