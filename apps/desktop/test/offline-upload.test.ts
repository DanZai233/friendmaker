import assert from "node:assert/strict";
import { mkdtemp, rm } from "node:fs/promises";
import os from "node:os";
import path from "node:path";
import test from "node:test";
import { startWebServer } from "../src/web/server.js";

test("offline upload forwards the full drawing and surfaces device rejection", async (t) => {
  const root = await mkdtemp(path.join(os.tmpdir(), "friendmaker-offline-"));
  const server = await startWebServer({ port: 0, recoverySessionsRoot: root });
  t.after(async () => {
    await server.close();
    await rm(root, { recursive: true, force: true });
  });

  const address = "192.168.4.1";
  let key = "001122334455";
  const name = "小图.txt";
  const script = "CFG INPUT 65 45 1800\nW 120\nM -1 1\nL 0 3\nE\n";
  const localFetch = globalThis.fetch;
  let accepted = true;
  const upload = t.mock.method(globalThis, "fetch", async (url: string, init: RequestInit) => {
    assert.equal(url, `http://${address}/api/upload`);
    assert.equal(init.method, "POST");
    assert.equal(new Headers(init.headers).get("X-FriendMaker-Key"), key);
    assert.equal(init.redirect, "error");
    const contents = (init.body as FormData).get("script") as File;
    assert.equal(contents.name, name);
    assert.equal(await contents.text(), script);
    return accepted ? Response.json({ name }) :
      Response.json({ error: "Stop the current drawing first." }, { status: 409 });
  });

  function send(ip: string) {
    return localFetch(`${server.url}/api/offline/upload`, {
      method: "POST",
      headers: { "content-type": "application/json" },
      body: JSON.stringify({ address: ip, key, name, script }),
    });
  }

  assert.equal((await send("127.0.0.1")).status, 400);
  assert.equal(upload.mock.callCount(), 0);
  assert.equal((await send(address)).status, 200);
  key = "8DigitK_";
  const result = await send(address);
  assert.equal(result.status, 200);
  assert.deepEqual(await result.json(), { name, url: `http://${address}/` });
  accepted = false;
  const busy = await send(address);
  assert.equal(busy.status, 502);
  assert.deepEqual(await busy.json(), { error: "Stop the current drawing first." });
  assert.equal(upload.mock.callCount(), 3);
});
