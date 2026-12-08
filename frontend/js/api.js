/* ==========================================================================
   CloudFlow — thin fetch wrapper around the C++ REST API.
   Every function resolves with the `data` payload of
   { "success": true, "data": ... } and rejects with an Error carrying
   `.code` (backend error code) and `.status` (HTTP status).
   ========================================================================== */
const API = (() => {
  const BASE = '/api';

  async function request(path, options = {}) {
    let response;
    try {
      response = await fetch(BASE + path, {
        headers: { 'Content-Type': 'application/json' },
        ...options,
      });
    } catch (networkError) {
      const error = new Error('Cannot reach the CloudFlow server.');
      error.code = 'NETWORK_ERROR';
      error.status = 0;
      throw error;
    }

    let body = null;
    const text = await response.text();
    if (text) {
      try {
        body = JSON.parse(text);
      } catch (parseError) {
        body = null;
      }
    }

    if (!response.ok || !body || body.success !== true) {
      const info = body && body.error ? body.error : {};
      const error = new Error(info.message || `Request failed with HTTP ${response.status}.`);
      error.code = info.code || `HTTP_${response.status}`;
      error.status = response.status;
      throw error;
    }
    return body.data;
  }

  const post = (path) => request(path, { method: 'POST', body: '{}' });

  return {
    health: () => request('/health'),

    dashboard: () => request('/dashboard'),

    listJobs: () => request('/jobs'),
    getJob: (jobID) => request(`/jobs/${encodeURIComponent(jobID)}`),
    submitJob: (payload) =>
      request('/jobs', { method: 'POST', body: JSON.stringify(payload) }),
    setPriority: (jobID, priority) =>
      request(`/jobs/${encodeURIComponent(jobID)}/priority`, {
        method: 'PATCH',
        body: JSON.stringify({ priority }),
      }),
    failJob: (jobID) => post(`/jobs/${encodeURIComponent(jobID)}/fail`),

    queue: () => request('/queue'),
    transferQueue: () => post('/queue/transfer'),

    scheduler: () => request('/scheduler'),
    scheduleNext: () => post('/scheduler/next'),

    workers: () => request('/workers'),
    tick: () => post('/execution/tick'),

    history: () => request('/history'),

    loadDemo: () => post('/demo'),
    reset: () => post('/reset'),
  };
})();
