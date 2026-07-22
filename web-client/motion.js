'use strict';

// Presentation-only motion. It neither reads nor changes chat state, protocol
// messages, authentication, uploads, or WebRTC behavior.
(() => {
  const finePointer = window.matchMedia('(hover: hover) and (pointer: fine)');
  const reducedMotion = window.matchMedia('(prefers-reduced-motion: reduce)');
  const root = document.documentElement;
  const body = document.body;
  const aura = document.querySelector('.cursor-aura');
  const core = document.querySelector('.cursor-core');
  let pointerDown = null;
  let animationFrame = 0;
  let latestPoint = { x: -100, y: -100 };

  function canAnimatePointer() {
    return finePointer.matches && !reducedMotion.matches;
  }

  function renderPointer() {
    animationFrame = 0;
    root.style.setProperty('--pointer-x', `${latestPoint.x}px`);
    root.style.setProperty('--pointer-y', `${latestPoint.y}px`);
  }

  function schedulePointer(event) {
    latestPoint = { x: event.clientX, y: event.clientY };
    if (animationFrame === 0) {
      animationFrame = window.requestAnimationFrame(renderPointer);
    }
  }

  function clearGesture() {
    body.classList.remove('is-dragging');
    if (pointerDown && pointerDown.target) {
      pointerDown.target.classList.remove('is-gesture-lift');
    }
    pointerDown = null;
  }

  function refreshMode() {
    body.classList.toggle('has-custom-cursor', canAnimatePointer());
    if (!canAnimatePointer()) {
      clearGesture();
      aura.replaceChildren();
      core.replaceChildren();
    }
  }

  document.addEventListener('pointermove', (event) => {
    if (!canAnimatePointer()) {
      return;
    }
    schedulePointer(event);
    if (pointerDown && !pointerDown.dragging) {
      const distance = Math.hypot(event.clientX - pointerDown.x, event.clientY - pointerDown.y);
      if (distance > 7) {
        pointerDown.dragging = true;
        body.classList.add('is-dragging');
        pointerDown.target.classList.add('is-gesture-lift');
      }
    }
  }, { passive: true });

  document.addEventListener('pointerdown', (event) => {
    if (!canAnimatePointer() || event.pointerType !== 'mouse') {
      return;
    }
    const target = event.target.closest('button, summary, .attachment-button, .list-item');
    if (target) {
      pointerDown = { x: event.clientX, y: event.clientY, target, dragging: false };
    }
    body.classList.add('is-pointer-pressed');
  });

  document.addEventListener('pointerup', () => {
    body.classList.remove('is-pointer-pressed');
    clearGesture();
  });
  document.addEventListener('pointercancel', clearGesture);
  window.addEventListener('blur', clearGesture);
  finePointer.addEventListener('change', refreshMode);
  reducedMotion.addEventListener('change', refreshMode);
  refreshMode();
})();
