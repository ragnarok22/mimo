import test from "node:test";
import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { getImage, checkBoard, flash } from "../installer/flash.mjs";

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
  let percent;
  await flash({async writeFlash(options) {
    assert.deepEqual(options.fileArray, [{data, address: 0}]);
    assert.equal(options.eraseAll, true);
    assert.equal(options.flashSize, "keep");
    assert.equal(options.calculateMD5Hash(data), meta.md5);
    options.reportProgress(0, 11, 20);
  }}, {data, meta}, n => percent = n);
  assert.equal(percent, 55);
  await assert.rejects(flash({writeFlash() { throw new Error("verify"); }}, {data, meta}), /verify/);
});
