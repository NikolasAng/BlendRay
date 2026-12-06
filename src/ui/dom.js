// Lightweight DOM helper utilities

export const $ = (id) => document.getElementById(id);

export function h(tag, props = {}, ...children) {
  const el = document.createElement(tag);
  for (const [k, v] of Object.entries(props)) {
    if (k === 'className') el.className = v;
    else if (k === 'dataset') Object.assign(el.dataset, v);
    else if (k.startsWith('on') && typeof v === 'function') el[k] = v;
    else if (v !== undefined && v !== null) {
      if (k in el) el[k] = v;
      else el.setAttribute(k, String(v));
    }
  }
  for (const c of children) {
    if (c !== null && c !== undefined && c !== false) el.append(c);
  }
  return el;
}

export function sliderRow(label, min, max, step, value, onChange, onCommit) {
  const num = h('input', {
    type: 'number',
    min,
    max,
    step,
    value: Number(value).toFixed(step >= 1 ? 0 : 2),
  });
  const rng = h('input', {
    type: 'range',
    min,
    max,
    step,
    value,
  });

  rng.oninput = () => {
    const v = parseFloat(rng.value);
    num.value = v.toFixed(step >= 1 ? 0 : 2);
    onChange(v);
  };
  rng.onchange = () => {
    if (onCommit) onCommit(parseFloat(rng.value));
  };

  num.onchange = () => {
    let v = parseFloat(num.value);
    if (Number.isNaN(v)) v = value;
    rng.value = Math.max(min, Math.min(max, v));
    onChange(v);
    if (onCommit) onCommit(v);
  };

  return h('label', { className: 'r' }, h('em', { textContent: label }), rng, num);
}

export function selectEl(options, selectedIdx, onChange, ariaLabel) {
  const s = h(
    'select',
    {
      'aria-label': ariaLabel || '',
      onchange: (e) => onChange(parseInt(e.target.value, 10)),
    },
    ...options.map((label, i) =>
      h('option', { value: i, textContent: label, selected: i === selectedIdx })
    )
  );
  return s;
}

export function showToast(msg, duration = 4500) {
  const t = $('toast');
  if (!t) return;
  t.textContent = msg;
  t.style.display = 'block';
  clearTimeout(showToast._t);
  showToast._t = setTimeout(() => {
    t.style.display = 'none';
  }, duration);
}
