/* ==========================================================================
   CloudFlow: dashboard behaviour.
   All scheduling, queueing, heap ordering, registry lookups and history are
   performed by the C++ backend; this file only renders what the API returns.
   ========================================================================== */
(() => {
  'use strict';

  const VIEW_META = {
    dashboard: {
      title: 'Dashboard',
      subtitle: 'Follow jobs as they move from arrival to priority scheduling, worker execution, and history.',
    },
    submit: {
      title: 'Submit a job',
      subtitle: 'Add a new workload to the incoming FIFO queue and register it in the hash table.',
    },
    queue: {
      title: 'Incoming queue',
      subtitle: 'First-in, first-out waiting line where new jobs sit before entering the priority scheduler.',
    },
    scheduler: {
      title: 'Priority scheduler',
      subtitle: 'Binary max heap that always keeps the highest-priority job at the top (ties go to earlier arrivals).',
    },
    workers: {
      title: 'Workers',
      subtitle: 'Three parallel execution slots that process running jobs one tick at a time.',
    },
    registry: {
      title: 'Job registry',
      subtitle: 'Central 17-bucket hash table (separate chaining) that owns every job ever submitted.',
    },
    history: {
      title: 'Job history',
      subtitle: 'Singly linked list recording completed and failed jobs in the exact order they finished.',
    },
  };

  const STAGE_META = {
    Incoming: { label: 'Waiting in queue', sub: 'FIFO queue', view: 'queue' },
    Scheduled: { label: 'In priority heap', sub: 'Max heap', view: 'scheduler' },
    Running: { label: 'Running now', sub: 'Worker slots', view: 'workers' },
    Completed: { label: 'Completed', sub: 'History list', view: 'history' },
    Failed: { label: 'Failed', sub: 'History list', view: 'history' },
  };

  const STATUS_LABELS = {
    WAITING: 'Waiting',
    SCHEDULED: 'Scheduled',
    RUNNING: 'Running',
    COMPLETED: 'Completed',
    FAILED: 'Failed',
    IDLE: 'Idle',
    AVAILABLE: 'Free',
  };

  const SAMPLE_JOBS = [
    { jobID: 'J101', userID: 'user-1', description: 'Image Processing', priority: 3, executionTime: 3 },
    { jobID: 'J102', userID: 'user-2', description: 'Database Backup', priority: 9, executionTime: 2 },
    { jobID: 'J103', userID: 'user-3', description: 'Video Rendering', priority: 5, executionTime: 4 },
    { jobID: 'J104', userID: 'user-4', description: 'AI Inference', priority: 10, executionTime: 1 },
  ];

  const POLL_INTERVAL_MS = 3000;
  const NODE_WIDTH = 122;
  const LEVEL_HEIGHT = 104;
  const NODE_HEIGHT = 64;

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

  function priorityWord(value) {
    const p = num(value);
    if (p >= 10) return 'Critical';
    if (p >= 9) return 'Urgent';
    if (p >= 7) return 'High';
    if (p >= 5) return 'Normal';
    if (p >= 3) return 'Below normal';
    return 'Low';
  }

  function statusBadge(status, overrideLabel) {
    const safe = String(status || 'UNKNOWN').toUpperCase();
    const label = overrideLabel || STATUS_LABELS[safe] || safe;
    return `<span class="badge status-${safe.toLowerCase()}">${escapeHtml(label)}</span>`;
  }

  function priorityPill(priority) {
    const value = num(priority);
    return `<span class="priority-pill p${value}" title="Priority ${value} (${priorityWord(value)})">P${value}</span>`;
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
    label.textContent = state.online ? 'Server connected' : 'Server unreachable';
    const live = $('live-pill');
    if (live) {
      live.classList.toggle('paused', !state.autoRefresh);
      live.setAttribute('aria-pressed', String(state.autoRefresh));
      live.innerHTML = `<span class="dot" aria-hidden="true"></span><span>${
        state.autoRefresh ? 'Auto-refresh: On' : 'Auto-refresh: Paused'
      }</span>`;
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

  function renderGuide(data) {
    const textEl = $('guide-text');
    const actionsEl = $('guide-actions');
    if (!textEl || !actionsEl || !data) return;

    const totals = data.totals || {};
    const workers = data.workers || {};
    const total = num(totals.total);
    const incoming = num(totals.incoming);
    const scheduled = num(totals.scheduled);
    const running = num(totals.running);
    const freeWorkers = num(workers.available);
    const topJob = state.scheduler && state.scheduler.max ? state.scheduler.max : null;

    if (total === 0) {
      textEl.textContent =
        'No jobs are in the system yet. Load the demo scenario to populate all five data structures at once, or submit your own custom job.';
      actionsEl.innerHTML = `
        <button class="btn primary sm" type="button" data-guide-action="demo">Load demo</button>
        <button class="btn ghost sm" type="button" data-guide-view="submit">Submit a job</button>`;
      return;
    }

    if (incoming > 0) {
      textEl.textContent = `${fmt(incoming)} job${incoming === 1 ? ' is' : 's are'} waiting in the incoming FIFO queue. Move ${
        incoming === 1 ? 'it' : 'them'
      } into the priority heap so the scheduler can rank ${incoming === 1 ? 'it' : 'them'} by urgency.`;
      actionsEl.innerHTML = `
        <button class="btn primary sm" type="button" data-guide-action="transfer">Move queue to heap</button>
        <button class="btn ghost sm" type="button" data-guide-view="queue">Inspect queue</button>`;
      return;
    }

    if (scheduled > 0 && freeWorkers > 0) {
      const nextHint = topJob
        ? `${topJob.jobID} (Priority ${topJob.priority}, ${priorityWord(topJob.priority)})`
        : 'the highest-priority job';
      textEl.textContent = `${fmt(scheduled)} job${scheduled === 1 ? ' is' : 's are'} ranked in the max heap and ${fmt(
        freeWorkers
      )} worker slot${freeWorkers === 1 ? ' is' : 's are'} free. Next up is ${nextHint}.`;
      actionsEl.innerHTML = `
        <button class="btn primary sm" type="button" data-guide-action="schedule">Assign top job</button>
        <button class="btn ghost sm" type="button" data-guide-view="scheduler">View heap tree</button>`;
      return;
    }

    if (running > 0) {
      const busyNote =
        scheduled > 0 && freeWorkers === 0
          ? ` All ${fmt(workers.total)} workers are busy (${fmt(scheduled)} more waiting in the heap).`
          : '';
      textEl.textContent = `${fmt(running)} job${running === 1 ? ' is' : 's are'} currently executing on workers.${busyNote} Run 1 execution tick to advance progress.`;
      actionsEl.innerHTML = `
        <button class="btn primary sm" type="button" data-guide-action="tick">Run 1 tick</button>
        <button class="btn ghost sm" type="button" data-guide-view="workers">Inspect workers</button>`;
      return;
    }

    textEl.textContent = `All ${fmt(total)} submitted job${
      total === 1 ? ' has' : 's have'
    } finished and moved into Job history. Submit another job or reset to run a fresh simulation.`;
    actionsEl.innerHTML = `
      <button class="btn primary sm" type="button" data-guide-view="history">View job history</button>
      <button class="btn ghost sm" type="button" data-guide-view="submit">Submit another job</button>`;
  }

  function renderDashboard(data) {
    if (!data) return;
    renderGuide(data);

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
    setText('stat-finished', fmt(num(totals.completed) + num(totals.failed)));
    setText('stat-completed', fmt(totals.completed));
    setText('stat-failed', fmt(totals.failed));

    setText('stat-total-meta', `${fmt(registry.buckets)} buckets, load ${num(registry.loadFactor).toFixed(2)}`);
    setText('stat-incoming-meta', `Capacity: ${fmt(data.queueCapacity)} slots`);
    setText('stat-scheduled-meta', `${fmt(data.heapSize)} ranked in max heap`);
    setText('stat-running-meta', `${fmt(workers.available)} of ${fmt(workers.total)} workers free`);
    setText('pipeline-tick', `Clock: Tick ${fmt(data.tick)}`);
    setText('workers-summary', `${fmt(workers.available)} / ${fmt(workers.total)} free`);
    setText('active-count', `${fmt(totals.running)} running`);

    // Interactive pipeline stages (4 stages: Completed and Failed merged into Finished)
    const pipeline = data.pipeline || [];
    const stageCount = (name) => {
      const found = pipeline.find((s) => s.stage === name);
      return found ? num(found.count) : 0;
    };
    const completedCount = stageCount('Completed');
    const failedCount = stageCount('Failed');
    const mergedStages = [
      { label: 'Waiting in queue', count: stageCount('Incoming'), sub: 'FIFO queue', view: 'queue' },
      { label: 'In priority heap', count: stageCount('Scheduled'), sub: 'Max heap', view: 'scheduler' },
      { label: 'Running now', count: stageCount('Running'), sub: 'Worker slots', view: 'workers' },
      {
        label: 'Finished',
        count: completedCount + failedCount,
        subHtml: `<span class="stat-ok">${fmt(completedCount)} ok</span> <span class="stat-err">${fmt(failedCount)} failed</span>`,
        view: 'history',
      },
    ];
    const maxStage = Math.max(1, ...mergedStages.map((s) => s.count));
    $('pipeline').innerHTML = mergedStages
      .map(
        (stage) => `
        <button class="pipe-stage" type="button" data-stage-view="${escapeHtml(stage.view)}"
                title="Open ${escapeHtml(stage.label)}">
          <span class="pipe-label">${escapeHtml(stage.label)}</span>
          <strong class="pipe-count">${fmt(stage.count)}</strong>
          <span class="pipe-sub">${stage.subHtml || escapeHtml(stage.sub)}</span>
          <span class="pipe-bar"><span style="width:${Math.round((stage.count / maxStage) * 100)}%"></span></span>
        </button>`
      )
      .join('');

    // Priority distribution
    const distribution = data.priorityDistribution || [];
    const maxPriority = Math.max(1, num(data.priorityDistributionMax) || 1);
    $('priority-chart').innerHTML = distribution
      .map(
        (row) => `
        <div class="prow${num(row.priority) >= 8 ? ' hot' : ''}" title="Priority ${escapeHtml(row.priority)} (${priorityWord(row.priority)}): ${fmt(row.count)} job(s)">
          <span class="prow-label">P${escapeHtml(row.priority)}</span>
          <span class="prow-track"><span style="width:${Math.round((num(row.count) / maxPriority) * 100)}%"></span></span>
          <span class="prow-count">${fmt(row.count)}</span>
        </div>`
      )
      .join('');

    // Worker availability
    $('worker-mini').innerHTML = (workers.list || [])
      .map((worker) => {
        const job = worker.job;
        return `
          <div class="wmini">
            <div class="wmini-top">
              <span class="wmini-id">Worker ${escapeHtml(worker.workerID)}</span>
              ${job ? statusBadge('RUNNING') : statusBadge('COMPLETED', 'Free')}
            </div>
            <span class="wmini-job">${
              job
                ? `<strong>${escapeHtml(job.jobID)}</strong>: ${escapeHtml(job.description)} (P${escapeHtml(job.priority)}, ${fmt(job.remainingTime)} of ${fmt(job.executionTime)} ticks left)`
                : 'Ready to accept the next scheduled job'
            }</span>
          </div>`;
      })
      .join('');

    // Registry stats
    const stats = [
      ['Hash buckets', fmt(registry.buckets)],
      ['Jobs stored', fmt(registry.jobs)],
      ['Collisions', fmt(registry.collisions)],
      ['Load factor', num(registry.loadFactor).toFixed(2)],
      ['History entries', fmt(data.historySize)],
      ['Ticks elapsed', fmt(data.tick)],
    ];
    $('registry-stats').innerHTML = stats
      .map(([label, value]) => `<div><dt>${label}</dt><dd>${value}</dd></div>`)
      .join('');

    // Active execution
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
                  <span class="muted">on Worker ${escapeHtml(entry.workerID)}:</span>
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
      : '<div class="empty-state show">No jobs are running right now. Assign the top job from the priority heap to start a worker.</div>';

    // Remaining jobs (priority heap in dispatch order, followed by incoming FIFO queue)
    const heapById = new Map(((state.scheduler && state.scheduler.heap) || []).map((job) => [job.jobID, job]));
    const scheduledRemaining = ((state.scheduler && state.scheduler.order) || []).map((entry) => ({
      ...(heapById.get(entry.jobID) || entry),
      _stageStatus: 'SCHEDULED',
      _stageLabel: 'In heap',
    }));
    const waitingRemaining = ((state.queue && state.queue.jobs) || []).map((job) => ({
      ...job,
      _stageStatus: 'WAITING',
      _stageLabel: 'In queue',
    }));
    const remaining = [...scheduledRemaining, ...waitingRemaining];
    setText('remaining-count', `${fmt(remaining.length)} remaining`);
    $('recent-body').innerHTML = remaining
      .map(
        (job) => `
        <tr>
          <td><span class="job-id">${escapeHtml(job.jobID)}</span><span class="sub">by ${escapeHtml(job.userID)}</span></td>
          <td><span class="desc">${escapeHtml(job.description)}</span></td>
          <td class="num">${priorityPill(job.priority)}</td>
          <td>${statusBadge(job._stageStatus, job._stageLabel)}</td>
          <td class="num nowrap">#${fmt(job.submissionSequence)}</td>
        </tr>`
      )
      .join('');
    emptyState('recent-empty', remaining.length === 0);

    // Pipeline quick actions
    const dashTransfer = $('dash-transfer-btn');
    const dashSchedule = $('dash-schedule-btn');
    const dashTick = $('dash-tick-btn');
    if (dashTransfer) dashTransfer.disabled = num(totals.incoming) === 0;
    if (dashSchedule) dashSchedule.disabled = num(totals.scheduled) === 0 || num(workers.available) === 0;
    if (dashTick) dashTick.disabled = num(totals.running) === 0;
  }

  function renderQueue(data) {
    const jobs = (data && data.jobs) || [];
    const chain = $('queue-chain');
    if (chain) {
      chain.innerHTML = jobs.length
        ? [
            '<span class="chain-anchor">Front (next out)</span>',
            ...jobs.map(
              (job) =>
                `<span class="chain-arrow">→</span><span class="chain-node"><strong>${escapeHtml(
                  job.jobID
                )}</strong><small>P${num(job.priority)}</small></span>`
            ),
            '<span class="chain-arrow">→</span><span class="chain-anchor">Rear (newest in)</span>',
          ].join('')
        : '';
    }
    const body = $('queue-body');
    if (!isTypingInside(body)) {
      body.innerHTML = jobs
        .map(
          (job) => `
          <tr>
            <td class="col-pos num">${fmt(job.position)}</td>
            <td><span class="job-id">${escapeHtml(job.jobID)}</span><span class="sub">Bucket ${fmt(job.hashBucket)}</span></td>
            <td>${escapeHtml(job.userID)}</td>
            <td><span class="desc">${escapeHtml(job.description)}</span></td>
            <td class="num">${priorityPill(job.priority)}</td>
            <td class="num nowrap">#${fmt(job.submissionSequence)}</td>
            <td>${statusBadge(job.status)}</td>
          </tr>`
        )
        .join('');
    }
    emptyState('queue-empty', jobs.length === 0);

    if (data) {
      $('queue-meta').textContent = `${fmt(data.size)} of ${fmt(data.capacity)} slots used`;
      $('queue-display').textContent = data.display ? `Queue order: ${data.display}` : '';
    }

    const transfer = $('transfer-btn');
    transfer.disabled = jobs.length === 0;
    transfer.textContent = jobs.length
      ? `Move ${jobs.length} job${jobs.length === 1 ? '' : 's'} to priority scheduler`
      : 'Move all to priority scheduler';
  }

  function renderScheduler(data) {
    if (!data) return;
    const heap = data.heap || [];
    const body = $('heap-body');

    if (!isTypingInside(body)) {
      body.innerHTML = heap
        .map(
          (node) => `
          <tr class="${node.isMax ? 'highlight' : ''}">
            <td class="col-pos num">${fmt(node.index)}</td>
            <td>
              <span class="job-id">${escapeHtml(node.jobID)}${node.isMax ? ' (Next)' : ''}</span>
              <span class="sub">${escapeHtml(node.description)}</span>
            </td>
            <td class="num">${priorityPill(node.priority)}</td>
            <td class="num nowrap">#${fmt(node.submissionSequence)}</td>
            <td>${statusBadge(node.status)}</td>
            <td class="col-actions">
              <span class="inline-update">
                <input class="inline-priority" type="number" min="1" max="10" step="1"
                       value="${num(node.priority)}" data-job="${escapeHtml(node.jobID)}"
                       aria-label="New priority for ${escapeHtml(node.jobID)}" />
                <button class="btn ghost sm" type="button" data-priority="${escapeHtml(node.jobID)}">Update</button>
              </span>
            </td>
          </tr>`
        )
        .join('');
    }

    emptyState('heap-empty', heap.length === 0);
    emptyState('order-empty', (data.order || []).length === 0);

    $('heap-meta').textContent = data.size > 0 && data.max
      ? `${fmt(data.size)} job${data.size === 1 ? '' : 's'} in heap, next up is ${data.max.jobID}`
      : 'Heap is currently empty';

    $('order-list').innerHTML = (data.order || [])
      .map(
        (job) => `
        <li>
          <span class="rank">#${fmt(job.rank)}</span>
          <span><strong>${escapeHtml(job.jobID)}</strong> <span class="order-desc">${escapeHtml(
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
        ? 'The heap is empty: transfer waiting jobs from the incoming queue first'
        : data.availableWorkers === 0
        ? 'All three workers are currently busy: advance execution ticks to free a slot'
        : 'Assign the highest-priority job to an available worker';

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
    const availableWidth = Math.max(canvas.clientWidth - 28, 320);
    const width = Math.max(availableWidth, slotsInDeepest * NODE_WIDTH);
    const height = levels * LEVEL_HEIGHT + 16;

    canvas.style.height = `${height + 20}px`;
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
        const isRoot = index === 0;
        const title = `${job.jobID}: ${job.description} (Priority ${job.priority}, ${priorityWord(job.priority)}, arrival #${job.submissionSequence})${isRoot ? ' - Root, next to run' : ''}`;
        return `<div class="heap-node${isRoot ? ' root' : ''}" title="${escapeHtml(title)}"
                     style="left:${pos.x.toFixed(1)}px; top:${pos.y.toFixed(1)}px">
                  <span class="hn-id">${escapeHtml(job.jobID)}${isRoot ? ' (Top)' : ''}</span>
                  <span class="hn-prio">P<b>${num(job.priority)}</b> #${fmt(job.submissionSequence)}</span>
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
                  <div><strong>Worker ${escapeHtml(worker.workerID)}</strong><small>Execution slot ${index + 1}</small></div>
                </div>
                ${statusBadge('COMPLETED', 'Free')}
              </header>
              <div class="worker-body">
                <div class="idle-note">Idle and ready to run the next job from the priority scheduler.</div>
              </div>
            </article>`;
        }
        const progress = num(job.progress);
        return `
          <article class="worker-card busy">
            <header>
              <div class="worker-id">
                <span class="worker-glyph">${escapeHtml(worker.workerID)}</span>
                <div><strong>Worker ${escapeHtml(worker.workerID)}</strong><small>Execution slot ${index + 1}</small></div>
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
                <div><dt>Total ticks</dt><dd>${fmt(job.executionTime)}</dd></div>
                <div><dt>Remaining</dt><dd>${fmt(job.remainingTime)}</dd></div>
              </dl>
              <div class="progress big${num(job.remainingTime) <= 1 ? ' warn' : ''}"><span style="width:${progress}%"></span></div>
              <div class="active-meta"><span>${progress}% complete</span><span>Clock: tick ${fmt(data.tick)}</span></div>
              <div class="worker-actions">
                <button class="btn danger sm" type="button" data-fail="${escapeHtml(job.jobID)}">Simulate failure</button>
              </div>
            </div>
          </article>`;
      })
      .join('');
  }

  function renderRegistry() {
    const jobs = (state.registry && state.registry.jobs) || [];
    const buckets = (state.registry && state.registry.buckets) || [];
    const stats = (state.registry && state.registry.registry) || {};
    const bucketStats = $('bucket-stats');
    if (bucketStats) {
      bucketStats.textContent = `${fmt(stats.collisions)} collision${
        num(stats.collisions) === 1 ? '' : 's'
      }, load factor ${num(stats.loadFactor).toFixed(2)}`;
    }
    const bucketGrid = $('bucket-grid');
    if (bucketGrid) {
      bucketGrid.innerHTML = buckets
        .map((bucket) => {
          const items = bucket.jobs || [];
          const hasCollision = items.length > 1;
          const chainHtml = items.length
            ? items
                .map(
                  (item) =>
                    `<span class="chain-arrow">→</span><span class="bucket-item status-${String(
                      item.status || ''
                    ).toLowerCase()}"><strong>${escapeHtml(item.jobID)}</strong><small>P${num(
                      item.priority
                    )}</small></span>`
                )
                .join('')
            : '<span class="bucket-empty">empty</span>';
          return `
            <div class="bucket-row${hasCollision ? ' collision' : ''}${items.length === 0 ? ' empty' : ''}">
              <span class="bucket-idx">[${fmt(bucket.index)}]${hasCollision ? ` ×${items.length}` : ''}</span>
              <div class="bucket-chain">${chainHtml}</div>
            </div>`;
        })
        .join('');
    }
    const body = $('registry-body');
    if (!isTypingInside(body)) {
      body.innerHTML = jobs
        .map(
          (job) => `
          <tr>
            <td><span class="job-id">${escapeHtml(job.jobID)}</span><span class="sub">Arrival #${fmt(job.submissionSequence)}</span></td>
            <td>${escapeHtml(job.userID)}</td>
            <td><span class="desc">${escapeHtml(job.description)}</span></td>
            <td class="num">${priorityPill(job.priority)}</td>
            <td class="num nowrap">${fmt(job.executionTime)} / ${fmt(job.remainingTime)}</td>
            <td class="num nowrap">${fmt(job.hashBucket)}</td>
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
    $('history-meta').textContent = `${fmt(data.size)} node${data.size === 1 ? '' : 's'} in linked list`;

    const historyChain = $('history-chain');
    if (historyChain) {
      historyChain.innerHTML = jobs.length
        ? [
            '<span class="chain-anchor">Head (oldest)</span>',
            ...jobs.map(
              (job) =>
                `<span class="chain-arrow">→</span><span class="chain-node status-${String(
                  job.status || ''
                ).toLowerCase()}"><strong>${escapeHtml(job.jobID)}</strong><small>${escapeHtml(
                  STATUS_LABELS[String(job.status || '').toUpperCase()] || job.status
                )}</small></span>`
            ),
            '<span class="chain-arrow">→</span><span class="chain-anchor">Tail (null)</span>',
          ].join('')
        : '';
    }

    $('history-body').innerHTML = jobs
      .map(
        (job) => `
        <tr class="finished-${String(job.status).toLowerCase()}">
          <td class="col-pos num">${fmt(job.position)}</td>
          <td><span class="job-id">${escapeHtml(job.jobID)}</span><span class="sub">by ${escapeHtml(job.userID)}</span></td>
          <td><span class="desc">${escapeHtml(job.description)}</span></td>
          <td class="num">${priorityPill(job.priority)}</td>
          <td class="num nowrap">${fmt(job.executionTime)} tick${num(job.executionTime) === 1 ? '' : 's'}</td>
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
      `<div><dt>${label}</dt><dd>${value === null || value === undefined || value === '' ? 'Not in this stage' : value}</dd></div>`;
    container.innerHTML = `
      <div class="result-card">
        <div class="result-head">
          <span class="mono"><strong>${escapeHtml(job.jobID)}</strong></span>
          ${statusBadge(job.status)}
          ${priorityPill(job.priority)}
          <span class="chip">Hash bucket ${fmt(hashBucket !== undefined ? hashBucket : job.hashBucket)}</span>
          ${loc.heapIndex !== null && loc.heapIndex !== undefined ? `<span class="chip">Heap index ${fmt(loc.heapIndex)}</span>` : ''}
          ${loc.workerID ? `<span class="chip">Running on Worker ${escapeHtml(loc.workerID)}</span>` : ''}
        </div>
        <p class="muted">${escapeHtml(job.description)}</p>
        <dl class="result-grid">
          ${row('Submitted by', escapeHtml(job.userID))}
          ${row('Total work', `${fmt(job.executionTime)} ticks`)}
          ${row('Remaining', `${fmt(job.remainingTime)} ticks`)}
          ${row('Progress', `${fmt(job.progress)}%`)}
          ${row('Arrival order', `#${fmt(job.submissionSequence)}`)}
          ${row('Queue position', loc.queuePosition ? `#${fmt(loc.queuePosition)}` : 'None')}
          ${row('Heap index', loc.heapIndex !== null && loc.heapIndex !== undefined ? fmt(loc.heapIndex) : 'None')}
          ${row('History position', loc.historyPosition ? `#${fmt(loc.historyPosition)}` : 'None')}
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
      feedback.textContent = data.message || `Job '${payload.jobID}' submitted and placed in the incoming queue.`;
      toast('Job submitted', data.message || `'${payload.jobID}' is now waiting in the incoming queue.`, 'success');
      $('job-id').value = '';
      $('description').value = '';
      await refresh();
    } catch (error) {
      feedback.className = 'feedback err show';
      feedback.textContent = error.message;
      notifyError(error, 'Could not submit job');
    } finally {
      button.disabled = false;
      button.textContent = 'Submit job';
    }
  }

  async function loadSampleJobs(button) {
    button.disabled = true;
    const original = button.textContent;
    button.textContent = 'Adding samples…';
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
      toast('Sample jobs added', `${created} job(s) are now waiting in the incoming queue.`, 'success');
    }
    if (skipped.length > 0) {
      toast('Some samples were skipped', skipped.join('; '), 'error', 7000);
    }
  }

  async function transferQueue(button) {
    if (button) button.disabled = true;
    try {
      const data = await API.transferQueue();
      toast('Moved to priority heap', data.message, 'success');
      await refresh();
    } catch (error) {
      notifyError(error, 'Could not transfer queue');
    } finally {
      renderQueue(state.queue);
      renderDashboard(state.dashboard);
    }
  }

  async function scheduleNext(button) {
    if (button) button.disabled = true;
    try {
      const data = await API.scheduleNext();
      toast('Assigned to worker', data.message, 'success');
      await refresh();
    } catch (error) {
      notifyError(error, 'Could not assign job');
      await refresh({ silent: true });
    } finally {
      renderScheduler(state.scheduler);
      renderDashboard(state.dashboard);
    }
  }

  async function advanceTick(button) {
    if (button) button.disabled = true;
    try {
      const data = await API.tick();
      const type = data.completedCount > 0 ? 'success' : 'info';
      toast(`Clock advanced to tick ${data.tick}`, data.message, type);
      await refresh();
    } catch (error) {
      notifyError(error, 'Could not run tick');
    } finally {
      renderWorkers(state.workers);
      renderDashboard(state.dashboard);
    }
  }

  async function failJob(jobID, button) {
    if (button) button.disabled = true;
    try {
      const data = await API.failJob(jobID);
      toast('Job marked as failed', data.message, 'error');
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

  async function loadDemoScenario(button) {
    if (button) button.disabled = true;
    try {
      const data = await API.loadDemo();
      toast('Demo scenario loaded', data.message, 'success');
      await refresh();
    } catch (error) {
      notifyError(error, 'Could not load demo scenario');
    } finally {
      if (button) button.disabled = false;
    }
  }

  async function resetSimulation(button) {
    if (button) button.disabled = true;
    try {
      const data = await API.reset();
      $('search-result').innerHTML = '';
      toast('Simulation cleared', data.message, 'info');
      await refresh();
    } catch (error) {
      notifyError(error, 'Could not reset simulation');
    } finally {
      if (button) button.disabled = false;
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

  function syncThemeUI() {
    const theme = document.documentElement.getAttribute('data-theme') === 'dark' ? 'dark' : 'light';
    const button = $('theme-toggle');
    const label = $('theme-label');
    if (button) {
      button.setAttribute('aria-pressed', String(theme === 'dark'));
      const svg = button.querySelector('svg');
      if (svg) {
        svg.innerHTML =
          theme === 'dark'
            ? '<circle cx="12" cy="12" r="4" /><path d="M12 2v3M12 19v3M2 12h3M19 12h3M4.9 4.9l2.1 2.1M17 17l2.1 2.1M19.1 4.9L17 7M7 17l-2.1 2.1" />'
            : '<path d="M21 12.8A9 9 0 1 1 11.2 3a7 7 0 0 0 9.8 9.8z" />';
      }
    }
    if (label) label.textContent = theme === 'dark' ? 'Light mode' : 'Dark mode';
  }

  function toggleTheme() {
    const root = document.documentElement;
    const next = root.getAttribute('data-theme') === 'dark' ? 'light' : 'dark';
    root.classList.add('theme-switching');
    root.setAttribute('data-theme', next);
    try {
      localStorage.setItem('cloudflow-theme', next);
    } catch (_) {}
    syncThemeUI();
    requestAnimationFrame(() => {
      requestAnimationFrame(() => root.classList.remove('theme-switching'));
    });
  }

  function syncPriorityLabel() {
    const slider = $('priority');
    const valueEl = $('priority-value');
    const labelEl = $('priority-label');
    if (!slider) return;
    if (valueEl) valueEl.textContent = slider.value;
    if (labelEl) labelEl.textContent = priorityWord(slider.value);
  }

  function bindEvents() {
    $('nav').addEventListener('click', (event) => {
      const button = event.target.closest('.nav-item');
      if (button) setView(button.dataset.view);
    });

    document.querySelectorAll('[data-nav]').forEach((button) => {
      button.addEventListener('click', () => setView(button.dataset.nav));
    });

    // Interactive pipeline stages jump directly to their data-structure view
    $('pipeline').addEventListener('click', (event) => {
      const stageBtn = event.target.closest('[data-stage-view]');
      if (stageBtn) setView(stageBtn.dataset.stageView);
    });

    // Live Next Step guide actions
    $('guide-actions').addEventListener('click', (event) => {
      const actionBtn = event.target.closest('[data-guide-action]');
      if (actionBtn) {
        const action = actionBtn.dataset.guideAction;
        if (action === 'demo') loadDemoScenario(actionBtn);
        else if (action === 'transfer') transferQueue(actionBtn);
        else if (action === 'schedule') scheduleNext(actionBtn);
        else if (action === 'tick') advanceTick(actionBtn);
        return;
      }
      const viewBtn = event.target.closest('[data-guide-view]');
      if (viewBtn) setView(viewBtn.dataset.guideView);
    });

    const themeToggle = $('theme-toggle');
    if (themeToggle) themeToggle.addEventListener('click', toggleTheme);
    $('refresh-btn').addEventListener('click', () => refresh());
    $('demo-btn').addEventListener('click', (event) => loadDemoScenario(event.currentTarget));
    $('reset-sim-btn').addEventListener('click', (event) => resetSimulation(event.currentTarget));
    $('dash-transfer-btn').addEventListener('click', (event) => transferQueue(event.currentTarget));
    $('dash-schedule-btn').addEventListener('click', (event) => scheduleNext(event.currentTarget));
    $('dash-tick-btn').addEventListener('click', (event) => advanceTick(event.currentTarget));
    $('live-pill').addEventListener('click', () => {
      state.autoRefresh = !state.autoRefresh;
      renderServerState();
      toast(
        state.autoRefresh ? 'Auto-refresh turned on' : 'Auto-refresh paused',
        state.autoRefresh
          ? 'The dashboard will check the server every 3 seconds.'
          : 'Click Refresh (or press R) whenever you want to fetch the latest state.',
        'info'
      );
    });

    $('submit-form').addEventListener('submit', submitJob);
    $('priority').addEventListener('input', syncPriorityLabel);
    $('reset-btn').addEventListener('click', () => {
      $('submit-form').reset();
      syncPriorityLabel();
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
    syncThemeUI();
    syncPriorityLabel();
    bindEvents();
    await refresh({ silent: true });
    schedulePoll();
  });
})();
