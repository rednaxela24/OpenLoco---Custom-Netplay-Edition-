// The slider moves the hero from afternoon to night by fading six pictures of the same place.
// Past dusk the whole page follows.
const root = document.documentElement;
const slider = document.getElementById('zeit');
const clock = document.getElementById('uhrzeit');
const layers = [...document.querySelectorAll('.szene img')];
const stops = [0, .34, .52, .64, .8, 1];
const words = clock.dataset.words.split('|');
let auto = 0;

function show(v) {
  layers.forEach((img, i) => { if (i) img.style.opacity = Math.min(1, Math.max(0, (v - stops[i - 1]) / (stops[i] - stops[i - 1]))); });
  const text = words[v < .2 ? 0 : v < .46 ? 1 : v < .72 ? 2 : 3];
  clock.value = text;
  slider.setAttribute('aria-valuetext', text);
  const night = v >= .6;
  root.dataset.time = night ? 'night' : 'day';
  document.querySelector('meta[name=theme-color]').content = night ? '#101917' : '#dbe3df';
}

slider.addEventListener('input', () => { cancelAnimationFrame(auto); auto = 0; show(slider.value / 100); });
const atNight = root.dataset.time === 'night';
slider.value = atNight ? 100 : 0;
show(slider.value / 100);

// The other pictures come after the page is up; then the sun sinks once, up to the first lit
// windows, so everybody sees what the slider does.
addEventListener('load', async () => {
  const rest = layers.filter(i => i.dataset.srcset);
  rest.forEach(i => { i.srcset = i.dataset.srcset; i.src = i.dataset.src; });
  await Promise.all(rest.map(i => i.decode().catch(() => {})));
  if (atNight || slider.value !== '0' || matchMedia('(prefers-reduced-motion: reduce)').matches) return;
  const t0 = performance.now(), goal = 50, ms = 3800;
  auto = requestAnimationFrame(function step(t) {
    const k = Math.min(1, Math.max(0, (t - t0) / ms));
    slider.value = goal * (1 - (1 - k) ** 2);
    show(slider.value / 100);
    if (k < 1) auto = requestAnimationFrame(step);
  });
});

// One big button on the poster; the player's own controls take over after that.
const video = document.querySelector('video'), play = document.querySelector('.ab');
play.hidden = false;
video.controls = false;
const begin = () => { play.hidden = true; video.controls = true; };
play.addEventListener('click', () => { begin(); video.focus(); video.play().catch(() => {}); });
video.addEventListener('play', begin);

document.querySelectorAll('.wechsel input').forEach(r => r.addEventListener('change', () => {
  document.querySelectorAll('.wechsel img').forEach(i => i.classList.toggle('an', i.dataset.ort === r.value));
}));
