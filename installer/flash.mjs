// Only the factory build can be flashed. No URL parameters or local files.
export async function getImage(fetchFile = fetch) {
  const read = async path => {
    const response = await fetchFile(path, {cache: 'no-store', redirect: 'error'});
    if (!response.ok) throw new Error('download');
    return response;
  };
  const meta = await (await read('./firmware.json')).json();
  if (meta.board !== 'ESP32-S3-Touch-AMOLED-1.75C' ||
      meta.profile !== 'factory' || !/^[a-f0-9]{40}$/.test(meta.version) ||
      !/^[a-f0-9]{32}$/.test(meta.md5) || !/^[a-f0-9]{64}$/.test(meta.sha256)) {
    throw new Error('manifest');
  }
  const data = new Uint8Array(await (await read('./mimo.factory.bin')).arrayBuffer());
  const bytes = new Uint8Array(await crypto.subtle.digest('SHA-256', data));
  const digest = Array.from(bytes, value => value.toString(16).padStart(2, '0')).join('');
  if (digest !== meta.sha256 || data.length !== meta.size || data.length < 65560 ||
      data.length % 4 || data[0] !== 0xe9 || data[65536] !== 0xe9 ||
      data[12] !== 9 || data[65548] !== 9) throw new Error('checksum');
  return {meta, data};
}

export async function checkBoard(loader) {
  await loader.main();
  if (loader.chip.CHIP_NAME !== 'ESP32-S3') throw new Error('chip');
  if (await loader.detectFlashSize() !== '32MB') throw new Error('capacity');
  if (!loader.IS_STUB) throw new Error('stub');
}

export async function flash(loader, image, progress) {
  progress(0, 'erasing');
  await loader.writeFlash({
    fileArray: [{data: image.data, address: 0}],
    flashSize: 'keep', flashFreq: 'keep', flashMode: 'keep',
    compress: true, eraseAll: true,
    // esptool starts reporting after erase. A full transfer still needs readback.
    reportProgress: (_, done, total) => {
      progress(Math.floor(done * 100 / total), done === total ? 'verifying' : 'writing');
    },
    // The downloaded bytes were checked with SHA-256. esptool compares the
    // bootloader's MD5 readback with this precomputed digest before returning.
    calculateMD5Hash: () => image.meta.md5,
  });
}
