// Minimal ZIP writer for the session export: files are stored without compression

const crc32Table = Array.from({ length: 256 }, (_, n) => {
    for (let i = 0; i < 8; i++) n = n & 1 ? (n >>> 1) ^ 0xEDB88320 : n >>> 1;
    return n >>> 0;
});

function crc32(bytes) {
    let crc = 0xFFFFFFFF;
    for (const byte of bytes) crc = (crc >>> 8) ^ crc32Table[(crc ^ byte) & 0xFF];
    return (crc ^ 0xFFFFFFFF) >>> 0;
}

// Little-endian record from [size in bytes, value] pairs
function zipRecord(fields) {
    const view = new DataView(new ArrayBuffer(fields.reduce((sum, [size]) => sum + size, 0)));
    let pos = 0;
    fields.forEach(([size, value]) => {
        if (size === 2) view.setUint16(pos, value, true);
        else view.setUint32(pos, value, true);
        pos += size;
    });
    return new Uint8Array(view.buffer);
}

// files: Map of file name -> text content
function createZip(files, date = new Date()) {
    const encoder = new TextEncoder();
    const dosTime = (date.getHours() << 11) | (date.getMinutes() << 5) | (date.getSeconds() >> 1);
    const dosDate = ((date.getFullYear() - 1980) << 9) | ((date.getMonth() + 1) << 5) | date.getDate();
    const local = [];
    const central = [];
    let offset = 0;
    let centralSize = 0;

    files.forEach((text, fileName) => {
        const name = encoder.encode(fileName);
        const data = encoder.encode(text);
        // Version 2.0, UTF-8 names, stored, time, date, CRC, sizes, name length, no extra field
        const common = [[2, 20], [2, 0x0800], [2, 0], [2, dosTime], [2, dosDate], [4, crc32(data)],
            [4, data.length], [4, data.length], [2, name.length], [2, 0]];
        const localHeader = zipRecord([[4, 0x04034B50], ...common]);
        // No comment, disk 0, no attributes, offset of the local header
        const centralHeader = zipRecord([[4, 0x02014B50], [2, 20], ...common,
            [2, 0], [2, 0], [2, 0], [4, 0], [4, offset]]);
        local.push(localHeader, name, data);
        central.push(centralHeader, name);
        offset += localHeader.length + name.length + data.length;
        centralSize += centralHeader.length + name.length;
    });

    const end = zipRecord([[4, 0x06054B50], [2, 0], [2, 0], [2, files.size], [2, files.size],
        [4, centralSize], [4, offset], [2, 0]]);
    return new Blob([...local, ...central, end], { type: 'application/zip' });
}
