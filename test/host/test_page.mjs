// Test of the phone page's game controller support in headless Chromium, with a fake controller and
// a fake tank link. Needs node 22+ and chromium:  node test/host/test_page.mjs
import {spawn} from "node:child_process";
import {createServer} from "node:http";
import {mkdtempSync, readFileSync, rmSync} from "node:fs";
import {tmpdir} from "node:os";
import {join} from "node:path";

const html = readFileSync(new URL("../../web/index.html", import.meta.url));
const srv = createServer((_, r) => { r.setHeader("content-type", "text/html"); r.end(html); });
await new Promise(r => srv.listen(0, "127.0.0.1", r));
const dir = mkdtempSync(join(tmpdir(), "tankpage-"));
const br = spawn("chromium", ["--headless=new", "--no-first-run", "--remote-debugging-port=0",
  "--window-size=420,860", "--host-resolver-rules=MAP tank.test 127.0.0.1", `--user-data-dir=${dir}`, "about:blank"]);
const port = await new Promise((ok, no) => { let b = ""; br.stderr.on("data", d => { b += d;
  const m = b.match(/127\.0\.0\.1:(\d+)\/devtools/); if (m) ok(m[1]); }); setTimeout(() => no(new Error("no chromium: " + b)), 15000); });
const tab = (await (await fetch(`http://127.0.0.1:${port}/json`)).json()).find(t => t.type === "page");
const ws = new WebSocket(tab.webSocketDebuggerUrl); await new Promise(r => ws.onopen = r);
let id = 0; const wait = new Map(), errors = [];
ws.onmessage = e => { const m = JSON.parse(e.data); if (m.id) wait.get(m.id)(m);
  else if (m.method === "Runtime.exceptionThrown") errors.push(m.params.exceptionDetails.exception?.description); };
const cdp = (method, params = {}) => new Promise(r => { wait.set(++id, r); ws.send(JSON.stringify({id, method, params})); });
const js = async x => { const r = (await cdp("Runtime.evaluate", {expression: x, returnByValue: true})).result;
  if (r.exceptionDetails) throw new Error(x + ": " + r.exceptionDetails.exception?.description); return r.result.value; };
const sleep = ms => new Promise(r => setTimeout(r, ms));
let fails = 0; const check = (ok, what) => { console.log(ok ? "ok  " : "FAIL", what); if (!ok) fails++; };
const load = async () => { await cdp("Page.navigate", {url: `http://tank.test:${srv.address().port}/`}); await sleep(700); };

await cdp("Page.enable"); await cdp("Runtime.enable");
// 1. The real browser API on a plain http page, like the tank's.
await load();
check(await js("!isSecureContext && Array.isArray(pads())"), "controller API is usable on plain http");
// 2. Everything else with a fake controller and link.
await cdp("Page.addScriptToEvaluateOnNewDocument", {source: `
  window.sent=[];window.gp=null;
  navigator.getGamepads=()=>[null,window.gp];
  window.mk=(axes,o)=>({connected:true,index:1,id:"Pro Controller",mapping:"standard",axes,buttons:Array.from({length:17},()=>({pressed:false})),...o});
  window.WebSocket=class{constructor(){this.readyState=1;setTimeout(()=>this.onopen(),0)}send(s){sent.push({...JSON.parse(s),at:performance.now()})}close(){}};`});
await load();
const pad = async (axes, o = {}) => { await js(`gp=mk(${JSON.stringify(axes)},${JSON.stringify(o)})`); await sleep(150); };
const last = () => js("sent.at(-1)");
const press = async b => { await js(`gp.buttons[${b}].pressed=true`); await sleep(80); await js(`gp.buttons[${b}].pressed=false`); await sleep(80); };
const is = (m, o) => Object.entries(o).every(([k, v]) => m[k] === v);
const touch = async (type, x, y) => { await cdp("Input.dispatchMouseEvent", {type, x, y, button: "left", buttons: 1, clickCount: 1}); await sleep(120); };
const mid = sel => js(`(()=>{const r=document.querySelector("${sel}").getBoundingClientRect();return [r.x+r.width/2,r.y+r.height/2]})()`);

await pad([0, -1, 0, 0]);
check(is(await last(), {t: "d", x: 0, y: 0}), "stick held while connecting doesn't drive");
await pad([0.05, 0.05, 0, 0]); check(is(await last(), {x: 0, y: 0}), "small drift is ignored");
await pad([0, -1, 0, 0]); check(is(await last(), {t: "d", x: 0, y: 1}), "left stick forward drives forward");
await pad([1, 0, 0, 0]); check(is(await last(), {x: 1, y: 0}), "left stick right turns right");
await js("sent.length=0"); await sleep(1000);
const gap = await js("Math.max(...sent.slice(1).map((m,i)=>m.at-sent[i].at))");
check(gap < 200, `held stick keeps sending (longest gap ${Math.round(gap)} ms, failsafe 300)`);
await js("gp=null"); await sleep(100);
check(is(await last(), {t: "d", x: 0, y: 0}), "controller gone: stop");
await pad([0, -1, 0, 0]); check(is(await last(), {x: 0, y: 0}), "reconnect with the stick held doesn't drive");
await pad([0, 0, 0, 0]); await press(8); await pad([0, -1, 0, 1]);
check(is(await last(), {t: "k", l: 1, r: -1}), "Minus switches to one stick per track");
let [x, y] = await mid("#railL"); await touch("mousePressed", x, y);
check(is(await last(), {t: "k", l: 0, r: 0}), "touching one rail also stops the other track");
await touch("mouseReleased", x, y); check(is(await last(), {l: 0, r: 0}), "still stopped after the touch, sticks held");
await pad([0, 0, 0, 0]); await pad([0, -1, 0, -1]); check(is(await last(), {l: 1, r: 1}), "drives again after centring");
await press(8); check(is(await last(), {t: "d", x: 0, y: 0}), "switching mode while driving stops");
await pad([0, 0, 0, 0]); await pad([0, -1, 0, 0]); await js("$('gear').click()"); await sleep(100);
check((await js("sent.filter(m=>m.t!=='p').at(-1).y")) === 0 && (await last()).t === "p", "opening settings stops");
await js("$('close').click()"); await sleep(100); check(is(await last(), {t: "d", y: 0}), "closing settings with the stick held doesn't drive");
await pad([0, 0, 0, 0], {mapping: ""}); await pad([0, -1, 0, 0], {mapping: ""}); check(is(await last(), {t: "d", y: 1}), "unknown layout still drives in Stick mode");
await js("setMode('tank')"); await pad([0, 0, 0, 0], {mapping: ""}); await pad([0, -1, 0, -1], {mapping: ""});
check(is(await last(), {t: "k", l: 0, r: 0}), "unknown layout doesn't drive in Tank mode");
await js("navigator.getGamepads=()=>{throw new Error('blocked')};$('gear').click()"); await sleep(100);
check((await js("$('o_pad').textContent")).includes("blocks"), "says so when the browser blocks controllers");
await js("$('close').click();setMode('arcade');gp=null"); [x, y] = await mid("#pad");
await touch("mousePressed", x, y - 60); check((await last()).y > 0.2, "touch still works"); await touch("mouseReleased", x, y);
check(is(await last(), {x: 0, y: 0}), "touch release stops");
check(!errors.length, "no page errors " + errors.join("; "));
if (process.argv[2]) { const {writeFileSync} = await import("node:fs"); await js("navigator.getGamepads=()=>[gp]"); await pad([0, 0, 0, 0]); await pad([.4, -.6, 0, 0]); await sleep(2800);
  writeFileSync(process.argv[2], Buffer.from((await cdp("Page.captureScreenshot")).result.data, "base64")); }
console.log(fails ? `${fails} FAILED` : "all page tests passed");
br.kill(); srv.close(); ws.close(); await sleep(500); rmSync(dir, {recursive: true, force: true, maxRetries: 5});
process.exit(fails ? 1 : 0);
