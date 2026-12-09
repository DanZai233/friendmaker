import assert from "node:assert/strict";
import { mkdtemp, rm } from "node:fs/promises";
import { tmpdir } from "node:os";
import path from "node:path";
import test from "node:test";
import { startWebServer } from "../src/web/server.js";

test("the S3 workspace serves its own UI and proxies only supported device controls", async (t) => {
  const root = await mkdtemp(path.join(tmpdir(), "friendmaker-s3-test-"));
  const app = await startWebServer({ port: 0, s3ResourcesRoot: root, recoverySessionsRoot: root });
  t.after(async () => {
    await app.close();
    await rm(root, { recursive: true, force: true });
  });

  const localFetch = globalThis.fetch;
  const home = await localFetch(app.url).then((response) => response.text());
  assert.match(home, /<title>Friend Maker S3<\/title>/u);
  assert.match(home, /\/s3\.js/u);
  assert.match(home, /刷入内置固件/u);
  assert.match(home, /data-language-select/u);
  assert.doesNotMatch(home, /蓝牙|手柄测试|Windows/u);
  for (const asset of ["/vendor/i18next.min.js", "/i18n-templates.js", "/s3I18n.js", "/i18n-runtime.js"]) {
    const response = await localFetch(app.url + asset);
    assert.equal(response.status, 200, asset);
    assert.match(response.headers.get("content-type") ?? "", /javascript/u);
    await response.text();
  }
  for (const route of ["/app.js", "/api/ports", "/api/firmware/info"]) {
    assert.equal((await localFetch(app.url + route)).status, 404);
  }

  const target = "192.168.4.1";
  const key = "8DigitK_";
  const library = {
    revision: 2,
    maxJobs: 32,
    storage: { totalBytes: 13565952, usedBytes: 20480, freeBytes: 13545472 },
    jobs: [{ name: "draw.txt", sizeBytes: 9821 }],
  };
  const request = (body: Record<string, unknown>) => localFetch(app.url + "/api/s3/device", {
    method: "POST",
    headers: { "content-type": "application/json" },
    body: JSON.stringify({ address: target, key, ...body }),
  });
  let expectedAction = "status";
  const upstream = t.mock.method(globalThis, "fetch", async (url: string, init: RequestInit) => {
    assert.equal(url, `http://${target}/api/${expectedAction}`);
    assert.equal(init.redirect, "error");
    assert.equal(new Headers(init.headers).get("X-FriendMaker-Key"), key);
    if (expectedAction === "status") {
      assert.equal(init.method, "GET");
      return Response.json({ usb: true, state: "ready", selected: "draw.txt" });
    }
    if (expectedAction === "library") {
      assert.equal(init.method, "GET");
      assert.equal(init.body, undefined);
      return Response.json(library);
    }
    assert.equal(init.method, "POST");
    if (expectedAction === "speed") {
      assert.equal((init.body as URLSearchParams).get("speed"), "fast");
    } else {
      assert.equal((init.body as URLSearchParams).get("name"), "draw.txt");
    }
    return Response.json({ ok: true });
  });

  assert.equal((await request({ action: "wifi" })).status, 400);
  assert.equal((await request({ address: "127.0.0.1", action: "status" })).status, 400);
  assert.equal((await request({ action: "speed", speed: "1ms" })).status, 400);
  assert.equal((await request({ action: "delete" })).status, 400);
  assert.equal(upstream.mock.callCount(), 0);
  assert.deepEqual(await (await request({ action: "status" })).json(), {
    result: { usb: true, state: "ready", selected: "draw.txt" },
  });
  expectedAction = "library";
  assert.deepEqual(await (await request({ action: "library" })).json(), { result: library });
  expectedAction = "select";
  assert.deepEqual(await (await request({ action: "select", name: "draw.txt" })).json(), { result: { ok: true } });
  expectedAction = "delete";
  assert.deepEqual(await (await request({ action: "delete", name: "draw.txt" })).json(), { result: { ok: true } });
  expectedAction = "speed";
  assert.deepEqual(await (await request({ action: "speed", speed: "fast" })).json(), { result: { ok: true } });
});
