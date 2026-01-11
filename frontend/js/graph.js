// graph.js — D3 force-directed graph visualization

const Graph = (() => {
  const svg = d3.select('#graph-svg');
  const container = document.getElementById('graph-container');
  let width = container.clientWidth;
  let height = container.clientHeight;

  // Layer groups (order = z-stacking)
  const g = svg.append('g').attr('class', 'graph-layer');
  const edgeGroup = g.append('g').attr('class', 'edges');
  const nodeGroup = g.append('g').attr('class', 'nodes');
  const labelGroup = g.append('g').attr('class', 'labels');

  let simulation = null;
  let nodes = [];
  let links = [];
  let nodeClickCallback = null;
  let pathNodeCount = 0;

  // Zoom & pan
  const zoom = d3.zoom()
    .scaleExtent([0.2, 4])
    .on('zoom', (event) => g.attr('transform', event.transform));
  svg.call(zoom);

  // Resize handler
  function handleResize() {
    width = container.clientWidth;
    height = container.clientHeight;
    svg.attr('width', width).attr('height', height);
  }
  window.addEventListener('resize', handleResize);
  handleResize();

  // Cursor proximity reveal — neighbor nodes/labels/edges fade in near the cursor
  svg.on('mousemove', function(event) {
    const [mx, my] = d3.pointer(event, g.node());

    nodeGroup.selectAll('.node-neighbor')
      .attr('opacity', function(d) {
        const dist = Math.hypot(d.x - mx, d.y - my);
        return Math.max(0.06, Math.min(0.7, 1.0 - dist / 250));
      });

    labelGroup.selectAll('.label-neighbor')
      .attr('opacity', function(d) {
        const dist = Math.hypot(d.x - mx, d.y - my);
        return Math.max(0, Math.min(0.8, 1.0 - dist / 180));
      });

    edgeGroup.selectAll('.edge-neighbor')
      .attr('opacity', function(d) {
        const midX = (d.source.x + d.target.x) / 2;
        const midY = (d.source.y + d.target.y) / 2;
        const dist = Math.hypot(midX - mx, midY - my);
        return Math.max(0.02, Math.min(0.4, 1.0 - dist / 250));
      });
  });

  // Build graph data from path + neighbors
  function buildGraphData(pathTitles, neighborsMap) {
    const nodeMap = new Map();
    const linkSet = new Set();
    nodes = [];
    links = [];
    pathNodeCount = pathTitles.length;

    // Path nodes
    pathTitles.forEach((title, i) => {
      const node = { id: title, type: 'path', pathIndex: i };
      nodeMap.set(title, node);
      nodes.push(node);
    });

    // Path edges
    for (let i = 0; i < pathTitles.length - 1; i++) {
      const key = `${pathTitles[i]}|${pathTitles[i + 1]}`;
      linkSet.add(key);
      links.push({ source: pathTitles[i], target: pathTitles[i + 1], type: 'path' });
    }

    // Neighbor nodes and edges
    for (const [parentTitle, neighbors] of Object.entries(neighborsMap)) {
      for (const nbr of neighbors) {
        if (nodeMap.has(nbr)) continue;
        const node = { id: nbr, type: 'neighbor', parent: parentTitle };
        nodeMap.set(nbr, node);
        nodes.push(node);

        const key = `${parentTitle}|${nbr}`;
        if (!linkSet.has(key)) {
          linkSet.add(key);
          links.push({ source: parentTitle, target: nbr, type: 'neighbor' });
        }
      }
    }
  }

  // Create force simulation
  function createSimulation() {
    if (simulation) simulation.stop();

    simulation = d3.forceSimulation(nodes)
      .force('link', d3.forceLink(links)
        .id(d => d.id)
        .distance(d => d.type === 'path' ? 150 : 70)
        .strength(d => d.type === 'path' ? 0.7 : 0.2))
      .force('charge', d3.forceManyBody()
        .strength(d => d.type === 'path' ? -500 : -60))
      .force('center', d3.forceCenter(width / 2, height / 2).strength(0.05))
      .force('collision', d3.forceCollide()
        .radius(d => d.type === 'path' ? 35 : 12))
      // Gently spread path nodes left-to-right
      .force('pathX', d3.forceX()
        .x(d => d.type === 'path'
          ? (d.pathIndex + 1) / (pathNodeCount + 1) * width * 0.7 + width * 0.15
          : width / 2)
        .strength(d => d.type === 'path' ? 0.15 : 0.005))
      .force('pathY', d3.forceY()
        .y(height / 2)
        .strength(d => d.type === 'path' ? 0.1 : 0.005))
      .alphaDecay(0.015)
      .on('tick', tick);
  }

  // Render nodes, edges, labels with staggered transitions
  function render() {
    // -- Edges --
    const edgeSel = edgeGroup.selectAll('line')
      .data(links, d => d.source.id ?? d.source + '|' + (d.target.id ?? d.target));
    edgeSel.exit().remove();

    const edgeEnter = edgeSel.enter().append('line')
      .attr('class', d => d.type === 'path' ? 'edge-path' : 'edge-neighbor')
      .attr('opacity', 0);

    edgeEnter.filter(d => d.type === 'path')
      .transition().delay((d, i) => i * 180).duration(600).ease(d3.easeCubicOut)
      .attr('opacity', 0.6);

    edgeEnter.filter(d => d.type !== 'path')
      .transition().delay(800).duration(400)
      .attr('opacity', 0.04);

    // -- Nodes --
    const nodeSel = nodeGroup.selectAll('circle').data(nodes, d => d.id);
    nodeSel.exit().transition().duration(300).attr('r', 0).remove();

    const nodeEnter = nodeSel.enter().append('circle')
      .attr('class', d => d.type === 'path' ? 'node-path' : 'node-neighbor')
      .attr('r', 0)
      .attr('opacity', 0)
      .on('click', (event, d) => {
        event.stopPropagation();
        if (nodeClickCallback) nodeClickCallback(d.id);
      })
      .call(drag());

    nodeEnter.filter(d => d.type === 'path')
      .transition().delay(d => d.pathIndex * 180).duration(500).ease(d3.easeCubicOut)
      .attr('r', 7)
      .attr('opacity', 1);

    nodeEnter.filter(d => d.type !== 'path')
      .transition().delay(800).duration(500)
      .attr('r', 2.5)
      .attr('opacity', 0.08);

    // -- Labels --
    const labelSel = labelGroup.selectAll('text').data(nodes, d => d.id);
    labelSel.exit().remove();

    const labelEnter = labelSel.enter().append('text')
      .attr('class', d => d.type === 'path' ? 'node-label node-label-path' : 'node-label label-neighbor')
      .attr('dy', d => d.type === 'path' ? -14 : -8)
      .attr('text-anchor', 'middle')
      .text(d => d.id.length > 24 ? d.id.slice(0, 22) + '\u2026' : d.id)
      .attr('opacity', 0);

    labelEnter.filter(d => d.type === 'path')
      .transition().delay(d => d.pathIndex * 180 + 200).duration(400)
      .attr('opacity', 1);

    // Neighbor labels start invisible, controlled by mousemove
    labelEnter.filter(d => d.type !== 'path')
      .attr('opacity', 0);
  }

  // Tick — update positions each frame
  function tick() {
    edgeGroup.selectAll('line')
      .attr('x1', d => d.source.x).attr('y1', d => d.source.y)
      .attr('x2', d => d.target.x).attr('y2', d => d.target.y);
    nodeGroup.selectAll('circle')
      .attr('cx', d => d.x).attr('cy', d => d.y);
    labelGroup.selectAll('text')
      .attr('x', d => d.x).attr('y', d => d.y);
  }

  // Drag behavior
  function drag() {
    return d3.drag()
      .on('start', (event, d) => {
        if (!event.active) simulation.alphaTarget(0.2).restart();
        d.fx = d.x; d.fy = d.y;
      })
      .on('drag', (event, d) => {
        d.fx = event.x; d.fy = event.y;
      })
      .on('end', (event, d) => {
        if (!event.active) simulation.alphaTarget(0);
        d.fx = null; d.fy = null;
      });
  }

  // -- Public API --

  function setPath(pathTitles, neighborsMap) {
    buildGraphData(pathTitles, neighborsMap);
    render();
    createSimulation();
    svg.transition().duration(600).call(zoom.transform, d3.zoomIdentity);
  }

  function clear() {
    if (simulation) simulation.stop();
    edgeGroup.selectAll('*').transition().duration(300).attr('opacity', 0).remove();
    nodeGroup.selectAll('*').transition().duration(300).attr('r', 0).remove();
    labelGroup.selectAll('*').transition().duration(300).attr('opacity', 0).remove();
    nodes = [];
    links = [];
  }

  function onNodeClick(cb) { nodeClickCallback = cb; }

  return { setPath, clear, onNodeClick };
})();
