import test from "node:test";
import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { getImage, checkBoard, flash } from "../installer/flash.mjs";
import { gazeDirection } from "../installer/gaze.mjs";

test("the gaze follows the cursor relative to the round display and stays bounded", () => {
  const screen = {left: 600, top: 120, width: 360, height: 360};
  assert.deepEqual(gazeDirection(screen, 780, 300), [0, 0]);
  const [x, y] = gazeDirection(screen, 720, 360);
  assert.ok(x < 0 && y > 0 && x === -y);
  const [right, up] = gazeDirection(screen, 20000, -5000);
  assert.ok(right > -x && up < 0 && Math.hypot(right, up) < 1);
  assert.deepEqual(gazeDirection({left: 0, top: 0, width: 180, height: 180}, 60, 120), [x, y]);
});

const data = new Uint8Array(0x10100);
for (const offset of [0, 0x10000]) {
  data[offset] = 0xe9;
  data[offset + 12] = 9;
}
const meta = {
  board: "ESP32-S3-Touch-AMOLED-1.75C", profile: "factory", version: "a".repeat(40),
  size: data.length, sha256: createHash("sha256").update(data).digest("hex"),
  md5: createHash("md5").update(data).digest("hex"),
};
function request(info, bytes = data) {
  return async (url, options) => {
    assert.equal(options.redirect, "error");
    if (url === "./firmware.json") return Response.json(info);
    assert.equal(url, "./mimo.factory.bin");
    return new Response(bytes);
  };
}

test("only intact public factory images can be selected", async () => {
  assert.deepEqual(await getImage(request(meta)), {data, meta});
  for (const patch of [{profile: "personal"}, {board: "ESP32-S3-Touch-AMOLED-1.75"}, {size: 1}])
    await assert.rejects(getImage(request({...meta, ...patch})));
  const corrupt = data.slice();
  corrupt[100] ^= 1;
  await assert.rejects(getImage(request(meta, corrupt)), /checksum/);
  await assert.rejects(getImage(async () => new Response(null, {status: 404})), /download/);
});

test("the USB check never writes, even on the intended board", async () => {
  const device = {
    main: async () => {}, chip: {CHIP_NAME: "ESP32-S3"},
    detectFlashSize: async () => "32MB", IS_STUB: true,
    writeFlash: () => assert.fail("unexpected write"),
  };
  await checkBoard(device);
  await assert.rejects(checkBoard({...device, chip: {CHIP_NAME: "ESP32"}}), /chip/);
  for (const size of ["16MB", undefined])
    await assert.rejects(checkBoard({...device, detectFlashSize: async () => size}), /capacity/);
  await assert.rejects(checkBoard({...device, IS_STUB: false}), /stub/);
});

test("merged image starts at zero with readback and reports progress", async () => {
  const steps = [];
  await flash({async writeFlash(options) {
    assert.deepEqual(options.fileArray, [{data, address: 0}]);
    assert.equal(options.eraseAll, true);
    assert.equal(options.flashSize, "keep");
    assert.equal(options.calculateMD5Hash(data), meta.md5);
    options.reportProgress(0, 0, 20);
    options.reportProgress(0, 11, 20);
    options.reportProgress(0, 20, 20);
  }}, {data, meta}, (n, phase) => steps.push([n, phase]));
  assert.deepEqual(steps, [[0, "erasing"], [0, "writing"], [55, "writing"], [100, "verifying"]]);
});

test("a failed readback at 100% never reports success", async () => {
  const phases = [];
  const loader = {async writeFlash(options) {
    options.reportProgress(0, 20, 20);
    throw new Error("verify");
  }};
  await assert.rejects(flash(loader, {data, meta}, (_, phase) => phases.push(phase)), /verify/);
  assert.deepEqual(phases, ["erasing", "verifying"]);
});
