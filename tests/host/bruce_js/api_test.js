// Bruce JS API checks, run on the host by run_tests.sh.
// serial.cmd("keys ...") is a host hook that queues wheel presses.
var display = require("display");
var keyboard = require("keyboard");
var dialog = require("dialog");
var storage = require("storage");
var wifi = require("wifi");
var ir = require("ir");
var subghz = require("subghz");
var serial = require("serial");
var device = require("device");
var notification = require("notification");

var failures = 0;

function check(name, cond) {
  if (!cond) {
    failures++;
    serial.println("FAIL " + name);
  }
}

function keys(list) {
  serial.cmd("keys " + list);
}

function throws(fn) {
  try {
    fn();
  } catch (e) {
    return true;
  }
  return false;
}

// ---- globals ----
check("version", BRUCE_VERSION === "1.17");
check("filepath", __filepath === "/scripts/api_test.js");
check("dirpath", __dirpath === "/scripts");
check("hex", to_hex_string(255) === "ff");
check("parse_int", parse_int("42") === 42);
check("to_string", to_string(12) === "12");
check("case", to_upper_case("ab") === "AB" && to_lower_case("CD") === "cd");
check("base64", btoa("hello") === "aGVsbG8=" && atob("aGVsbG8=") === "hello");
var r = random(5, 7);
check("random", r >= 5 && r < 7);
var t0 = now();
delay(1000);
check("delay", now() - t0 >= 1000);
check("require", require("display") === display);
check("require unknown", throws(function () { require("badusb"); }));
check("date", Date.now() > 0);
check("bind", (function () { return this.v; }).bind({ v: 3 })() === 3);
check("legacy globals", typeof fillScreen === "function" && typeof getSelPress === "function");

// ---- display ----
check("color", display.color(255, 0, 0) === 0xf800 && display.color(0, 0, 255) === 0x001f);
check("color8", display.color(255, 0, 0, 8) === 0xe0);
check("size", display.width() === 320 && display.height() === 170);
display.fill(0);
display.setTextSize(2);
display.setTextColor(display.color(255, 255, 255));
display.drawString("API test", 10, 10);
display.drawFillRect(0, 150, 320, 20, display.color(0, 80, 160));
var spr = display.createSprite(40, 20);
spr.fill(display.color(0, 255, 0));
spr.drawString("S", 2, 2);
spr.pushSprite(270, 10);
check("sprite delete", spr.deleteSprite() === 1);
var bmp = new Uint8Array(4 * 4 * 2);
display.drawBitmap(100, 100, bmp, 4, 4, 16);
check("bitmap size", throws(function () { display.drawBitmap(0, 0, bmp, 8, 8, 16); }));
var tv = dialog.createTextViewer("line one\nline two\nline three", { startY: 40, height: 40 });
check("textviewer lines", tv.getMaxLines() === 3 && tv.getLine(1) === "line two");
tv.close();

// ---- storage ----
storage.mkdir("/api");
storage.write("/api/a.txt", "AAAA");
storage.write("/api/a.txt", "BB");
check("write replaces", storage.read("/api/a.txt") === "BB");
storage.write("/api/a.txt", "CC", "append");
storage.append("/api/a.txt", "DD");
check("append", storage.read("/api/a.txt") === "BBCCDD");
storage.write("/api/a.txt", "xx", "write", "CC");
check("insert", storage.read("/api/a.txt") === "BBxxCCDD");
check("exists", storage.exists("/api/a.txt") && !storage.exists("/api/none.txt"));
check("read missing", throws(function () { storage.read("/api/none.txt"); }));
var bin = storage.read("/api/a.txt", true);
check("binary", bin.length === 8 && bin[0] === 66);
storage.write("/api/b.bin", new Uint8Array([1, 2, 3]));
check("write binary", storage.read("/api/b.bin", true)[2] === 3);
var list = storage.readdir("/api");
check("readdir", list.length === 2 && list[0] === "a.txt");
var typed = storage.readdir("/api", { withFileTypes: true });
check("readdir types", typed[0].name === "a.txt" && typed[0].size === 8 && typed[0].isDirectory === false);
check("rename", storage.rename("/api/b.bin", "/api/c.bin") && storage.exists("/api/c.bin"));
check("remove", storage.remove("/api/c.bin") && !storage.exists("/api/c.bin"));
storage.write({ fs: "littlefs", path: "/flash.txt" }, "int");
check("littlefs", storage.read({ fs: "littlefs", path: "/flash.txt" }) === "int");
check("littlefs is not sd", !storage.exists("/flash.txt"));
var space = storage.spaceSDCard();
check("space", space.total > 0 && space.free <= space.total);

// ---- dialogs and keyboard (keys queued for the next call) ----
keys("next sel");
check("choice array", dialog.choice(["a", "b", "c"]) === "b");
keys("next next sel");
check("choice pairs", dialog.choice([["One", "1"], ["Two", "2"], ["Three", "3"]]) === "3");
keys("sel");
check("choice object", dialog.choice({ First: "f", Second: "s" }) === "f");
keys("esc");
check("choice cancel", dialog.choice(["a"]) === "");
keys("next sel");
check("message right", dialog.message("Sure?", { left: "No", right: "Yes" }) === "right");
keys("sel");
check("message left", dialog.message("Sure?", { left: "No", right: "Yes" }) === "No");
// initial "ab": select 'a' (cursor starts on it), then go back to OK.
keys("sel prev prev prev prev prev sel");
check("keyboard", keyboard.keyboard("ab", 10, "Name") === "aba");
keys("esc");
check("keyboard cancel", keyboard.keyboard("zz") === "");
keys("next");
check("press flags", !keyboard.getSelPress());
delay(50);
check("next press", keyboard.getNextPress() && !keyboard.getNextPress());
keys("sel");
delay(50);
check("any press", keyboard.getAnyPress() && !keyboard.getSelPress());
keys("next sel next sel");
storage.mkdir("/api/sub");
storage.write("/api/sub/x.js", "1");
check("pick file", dialog.pickFile("/api", "js") === "/ext/api/sub/x.js");

// ---- device ----
check("battery", device.getBatteryCharge() === 87);
check("board", device.getBoard().indexOf("T-Embed") >= 0);
check("heap", device.getFreeHeapSize().psram_size > 0);
notification.blink("short");

// ---- radios ----
storage.write("/api/tv.ir", "Filetype: IR signals file\nVersion: 1\n");
check("ir tx", ir.transmitFile("/api/tv.ir") === true);
check("ir read", ir.read(1).indexOf("protocol: NEC") >= 0);
storage.write("/api/gate.sub", "Filetype: Flipper SubGhz Key File\n");
subghz.setFrequency(433.92);
keys("sel");
check("subghz refused", subghz.transmitFile("/api/gate.sub") === false);
check("subghz still refused", subghz.transmitFile("/api/gate.sub") === false);
check("subghz read", subghz.read(1).indexOf("Frequency: 433920000") >= 0);

// ---- wifi ----
check("not connected", wifi.connected() === false && wifi.getIPAddress() === null);
check("connect", wifi.connect("HomeNet", 5, "secret") === true && wifi.connected());
var nets = wifi.scan();
check("scan", nets.length === 3 && nets[0].SSID === "HomeNet" && nets[0].RSSI === -48 && nets[0].channel === 6 && nets[0].encryptionType === "WPA2_PSK");
var res = wifi.httpFetch("https://example.com/data", { method: "POST", body: { a: 1 }, headers: { "X-Test": "1" } });
check("fetch", res.ok && res.status === 200 && res.body.indexOf("value") > 0);
check("fetch headers", res.headers["content-type"] === "application/json");
var js = wifi.httpFetch("https://example.com/data", { responseType: "json" });
check("fetch json", js.body.value === 42);
var bn = wifi.httpFetch("https://example.com/data", { responseType: "binary" });
check("fetch binary", bn.body.length > 0 && bn.body[0] === 123);
var sv = wifi.httpFetch("https://example.com/data", { save: "/api/save.json" });
check("fetch save", sv.saved === true && storage.read("/api/save.json").indexOf("42") > 0);
check("fetch 404", wifi.httpFetch("https://example.com/404").ok === false);
check("fetch error", throws(function () { wifi.httpFetch("https://unreachable.test/"); }));
wifi.disconnect();

// ---- timers run after the main script ----
var ticks = 0;
var iv = setInterval(function () {
  ticks++;
  if (ticks === 3) clearInterval(iv);
}, 100);
setTimeout(function () {
  check("interval", ticks === 3);
  serial.println(failures === 0 ? "API OK" : "API FAILED " + failures);
}, 1000);
