// Measure the stationary display, so moving the face never moves its target.
export function gazeDirection({left, top, width, height}, x, y) {
  const dx = x - left - width / 2;
  const dy = y - top - height / 2;
  // Ease toward the rim without losing direction at the edges of the page.
  const distance = Math.hypot(dx, dy, width / 2) || 1;
  return [dx / distance, dy / distance];
}

export function bindGaze(display) {
  const reduced = matchMedia('(prefers-reduced-motion: reduce)');
  let pointer, frame;

  function update() {
    frame = null;
    const [x, y] = gazeDirection(display.getBoundingClientRect(), pointer.x, pointer.y);
    display.style.setProperty('--gaze-x', x);
    display.style.setProperty('--gaze-y', y);
  }

  function schedule() {
    if (pointer && frame == null) frame = requestAnimationFrame(update);
  }

  function reset() {
    if (frame != null) cancelAnimationFrame(frame);
    frame = pointer = null;
    display.style.removeProperty('--gaze-x');
    display.style.removeProperty('--gaze-y');
  }

  window.addEventListener('pointermove', event => {
    if (event.pointerType !== 'mouse' || reduced.matches) return;
    pointer = {x: event.clientX, y: event.clientY};
    schedule();
  }, {passive: true});
  window.addEventListener('scroll', schedule, {passive: true});
  window.addEventListener('resize', schedule);
  document.documentElement.addEventListener('pointerleave', reset);
  window.addEventListener('blur', reset);
  reduced.addEventListener('change', () => {
    if (reduced.matches) reset();
  });
}
