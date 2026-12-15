const boardList = document.querySelector("main");
const bar = document.querySelector("nav");
const controls = bar.querySelectorAll("[data-layout]");
const boards = [...boardList.querySelectorAll("article>a")];
function metrics() {
  document.documentElement.style.setProperty(
    "--original",
    1920 / devicePixelRatio + "px",
  );
  document.documentElement.style.setProperty("--bar", bar.offsetHeight + "px");
}
metrics();
new ResizeObserver(metrics).observe(bar);
window.addEventListener("resize", metrics);
function layout(type, focus) {
  const target =
    focus ||
    boards.find((a) => a.getBoundingClientRect().bottom > bar.offsetHeight);
  const prev = target?.parentElement.getBoundingClientRect().top;
  const anchor = prev !== undefined && prev < innerHeight;
  boardList.className = type;
  for (const c of controls)
    c.setAttribute("aria-pressed", String(c.dataset.layout === type));
  for (const a of boards) {
    a.scrollLeft = 0;
    a.scrollTop = 0;
    a.title = type === "native" ? "Fit to width" : "Inspect at 1:1";
  }
  if (anchor)
    window.scrollBy(0, target.parentElement.getBoundingClientRect().top - prev);
}
for (const c of controls) c.onclick = () => layout(c.dataset.layout);
for (const a of boards) {
  const img = a.querySelector("img");
  img.width = 1920;
  img.height = 1080;
  a.title = "Inspect at 1:1";
  a.addEventListener("click", (e) => {
    if (e.metaKey || e.ctrlKey || e.shiftKey || e.altKey) return;
    e.preventDefault();
    const r = img.getBoundingClientRect();
    const x = e.detail ? (e.clientX - r.left) / r.width : 0.5;
    const y = e.detail ? (e.clientY - r.top) / r.height : 0.5;
    layout(boardList.className === "native" ? "fit" : "native", a);
    window.scrollBy(0, a.getBoundingClientRect().top - bar.offsetHeight - 50);
    a.scrollLeft = img.clientWidth * x - a.clientWidth / 2;
    a.scrollTop = img.clientHeight * y - a.clientHeight / 2;
  });
}
