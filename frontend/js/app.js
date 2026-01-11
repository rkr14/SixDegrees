// app.js — main controller

(async () => {
  // DOM refs
  const sourceInput = document.getElementById('source-input');
  const targetInput = document.getElementById('target-input');
  const sourceSuggestions = document.getElementById('source-suggestions');
  const targetSuggestions = document.getElementById('target-suggestions');
  const findBtn = document.getElementById('find-btn');
  const pathInfo = document.getElementById('path-info');
  const pathDistance = document.getElementById('path-distance');
  const pathTime = document.getElementById('path-time');
  const statusText = document.getElementById('status-text');
  const ambientCanvas = document.getElementById('ambient-canvas');

  // -- Status helpers --
  function setStatus(msg) { statusText.textContent = msg; }

  function setLoading(on) {
    document.body.classList.toggle('loading', on);
    findBtn.disabled = on;
    findBtn.textContent = on ? 'Searching...' : 'Find Path';
  }

  // -- Debounce utility --
  function debounce(fn, ms) {
    let timer;
    return (...args) => { clearTimeout(timer); timer = setTimeout(() => fn(...args), ms); };
  }

  // -- Wikipedia title search --
  async function searchTitles(query) {
    if (query.length < 2) return [];
    try {
      const url = `https://en.wikipedia.org/w/rest.php/v1/search/title?q=${encodeURIComponent(query)}&limit=8`;
      const res = await fetch(url);
      if (!res.ok) return [];
      const data = await res.json();
      return (data.pages || []).map(p => ({ title: p.title, desc: p.description || '' }));
    } catch { return []; }
  }

  // -- HTML escape --
  function esc(s) {
    const d = document.createElement('div');
    d.textContent = s;
    return d.innerHTML;
  }

  // -- Render suggestion dropdown --
  function renderSuggestions(dropdown, results, input) {
    dropdown.innerHTML = '';
    if (!results.length) { dropdown.hidden = true; return; }
    results.forEach(r => {
      const li = document.createElement('li');
      li.dataset.title = r.title;
      li.innerHTML = `${esc(r.title)}${r.desc ? `<span class="suggestion-desc">${esc(r.desc)}</span>` : ''}`;
      li.addEventListener('click', () => {
        input.value = r.title;
        dropdown.hidden = true;
      });
      dropdown.appendChild(li);
    });
    dropdown.hidden = false;
  }

  // -- Autocomplete wiring --
  function setupAutocomplete(input, dropdown) {
    const update = debounce(async () => {
      const results = await searchTitles(input.value.trim());
      renderSuggestions(dropdown, results, input);
    }, 250);

    input.addEventListener('input', update);
    input.addEventListener('focus', update);

    // Close on outside click
    document.addEventListener('click', (e) => {
      if (!input.contains(e.target) && !dropdown.contains(e.target)) {
        dropdown.hidden = true;
      }
    });

    // Keyboard navigation
    input.addEventListener('keydown', (e) => {
      const items = dropdown.querySelectorAll('li');
      const active = dropdown.querySelector('.active');
      let idx = Array.from(items).indexOf(active);

      if (e.key === 'ArrowDown') {
        e.preventDefault();
        if (active) active.classList.remove('active');
        idx = (idx + 1) % items.length;
        items[idx]?.classList.add('active');
      } else if (e.key === 'ArrowUp') {
        e.preventDefault();
        if (active) active.classList.remove('active');
        idx = (idx - 1 + items.length) % items.length;
        items[idx]?.classList.add('active');
      } else if (e.key === 'Enter') {
        e.preventDefault();
        if (active) {
          input.value = active.dataset.title;
          dropdown.hidden = true;
        } else {
          findBtn.click();
        }
      }
    });
  }

  setupAutocomplete(sourceInput, sourceSuggestions);
  setupAutocomplete(targetInput, targetSuggestions);

  // -- Find Path --
  findBtn.addEventListener('click', findPath);

  // Enter in either input triggers search (if not already handled by autocomplete)
  [sourceInput, targetInput].forEach(el => {
    el.addEventListener('keydown', (e) => {
      if (e.key === 'Enter' && !e.defaultPrevented) findBtn.click();
    });
  });

  async function findPath() {
    const source = sourceInput.value.trim();
    const target = targetInput.value.trim();
    if (!source || !target) { setStatus('Enter both source and target articles.'); return; }

    setLoading(true);
    setStatus(`Searching path: ${source} \u2192 ${target}\u2026`);
    pathInfo.hidden = true;
    Graph.clear();
    Preview.hide();

    try {
      const res = await fetch('/api/v1/path', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ source, target }),
      });

      if (res.status === 404) {
        const err = await res.json();
        setStatus(err.detail || 'Article not found.');
        setLoading(false);
        return;
      }
      if (!res.ok) throw new Error(`HTTP ${res.status}`);

      const data = await res.json();
      if (!data.found) {
        setStatus(`No path found between "${source}" and "${target}".`);
        setLoading(false);
        return;
      }

      // Show path info
      pathDistance.textContent = `${data.distance} degree${data.distance !== 1 ? 's' : ''} of separation`;
      pathTime.textContent = `${data.computation_time_ms.toFixed(1)} ms${data.cached ? ' (cached)' : ''}`;
      pathInfo.hidden = false;

      setStatus('Fetching neighbors\u2026');

      // Fetch neighbors for each path node in parallel
      const neighborsMap = {};
      const neighborFetches = data.path.map(async (title) => {
        try {
          const nRes = await fetch(`/api/v1/neighbors/${encodeURIComponent(title)}?limit=15`);
          if (nRes.ok) {
            const nData = await nRes.json();
            neighborsMap[title] = nData.neighbors || [];
          }
        } catch { /* skip on failure */ }
      });
      await Promise.all(neighborFetches);

      Graph.setPath(data.path, neighborsMap);
      setStatus(`Path found: ${data.path.join(' \u2192 ')}`);

    } catch (err) {
      setStatus(`Error: ${err.message}`);
    } finally {
      setLoading(false);
    }
  }

  // -- Wire node clicks to Preview --
  Graph.onNodeClick((title) => Preview.show(title));

  // -- Ambient background particles --
  function initAmbient() {
    const ctx = ambientCanvas.getContext('2d');
    let w, h;
    const particles = [];
    const COUNT = 120;

    function resize() {
      w = ambientCanvas.width = window.innerWidth;
      h = ambientCanvas.height = window.innerHeight;
    }
    resize();
    window.addEventListener('resize', resize);

    for (let i = 0; i < COUNT; i++) {
      particles.push({
        x: Math.random() * w,
        y: Math.random() * h,
        vx: (Math.random() - 0.5) * 0.15,
        vy: (Math.random() - 0.5) * 0.15,
        r: Math.random() * 1.2 + 0.3,
        opacity: Math.random() * 0.08 + 0.02,
      });
    }

    function draw() {
      ctx.clearRect(0, 0, w, h);
      for (const p of particles) {
        p.x += p.vx;
        p.y += p.vy;
        if (p.x < 0) p.x = w;
        if (p.x > w) p.x = 0;
        if (p.y < 0) p.y = h;
        if (p.y > h) p.y = 0;

        ctx.beginPath();
        ctx.arc(p.x, p.y, p.r, 0, Math.PI * 2);
        ctx.fillStyle = `rgba(255,255,255,${p.opacity})`;
        ctx.fill();
      }
      requestAnimationFrame(draw);
    }
    draw();
  }
  initAmbient();

  // -- Initial health check --
  try {
    const res = await fetch('/api/v1/health');
    if (res.ok) {
      const health = await res.json();
      if (health.graph_loaded) {
        setStatus(`Graph loaded: ${health.nodes?.toLocaleString() || '?'} articles`);
      } else {
        setStatus('Graph engine not loaded.');
      }
    }
  } catch {
    setStatus('Cannot reach API server.');
  }
})();
