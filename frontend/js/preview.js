// preview.js — Wikipedia article preview panel

const Preview = (() => {
  const panel = document.getElementById('preview-panel');
  const titleEl = document.getElementById('preview-title');
  const imageEl = document.getElementById('preview-image');
  const extractEl = document.getElementById('preview-extract');
  const linkEl = document.getElementById('preview-link');
  const closeBtn = document.getElementById('close-preview');

  let currentTitle = null;
  const cache = new Map();

  closeBtn.addEventListener('click', hide);

  // Close on Escape
  document.addEventListener('keydown', (e) => {
    if (e.key === 'Escape') hide();
  });

  async function show(title) {
    if (currentTitle === title && panel.classList.contains('open')) return;
    currentTitle = title;

    // Show panel with loading state
    titleEl.textContent = title;
    extractEl.textContent = 'Loading...';
    imageEl.style.display = 'none';
    imageEl.src = '';
    linkEl.href = `https://en.wikipedia.org/wiki/${encodeURIComponent(title.replace(/ /g, '_'))}`;
    panel.classList.add('open');

    try {
      const data = cache.has(title)
        ? cache.get(title)
        : await fetchSummary(title);

      if (currentTitle !== title) return; // stale

      cache.set(title, data);
      extractEl.textContent = data.extract || 'No summary available.';

      if (data.thumbnail && data.thumbnail.source) {
        imageEl.src = data.thumbnail.source;
        imageEl.style.display = 'block';
      } else {
        imageEl.style.display = 'none';
      }

      if (data.content_urls && data.content_urls.desktop) {
        linkEl.href = data.content_urls.desktop.page;
      }
    } catch {
      if (currentTitle === title) {
        extractEl.textContent = 'Failed to load preview.';
      }
    }
  }

  async function fetchSummary(title) {
    const url = `https://en.wikipedia.org/api/rest_v1/page/summary/${encodeURIComponent(title.replace(/ /g, '_'))}`;
    const res = await fetch(url);
    if (!res.ok) throw new Error(`HTTP ${res.status}`);
    return res.json();
  }

  function hide() {
    panel.classList.remove('open');
    currentTitle = null;
  }

  return { show, hide };
})();
