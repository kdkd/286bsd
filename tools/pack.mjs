// Zero ends the stream. Controls 1 to 31 give literal counts. Two-byte
// matches can encode up to 34 bytes at a distance of 256, or up to 10
// bytes at a distance of 2048. Long matches use a 16-bit distance.
const shortMaxLength = 10;
const shortMaxDistance = 2048;
const nearMaxLength = 34;
const nearMaxDistance = 256;

export function pack(bytes) {
  const previous = new Int32Array(bytes.length).fill(-1);
  const positions = new Map();
  for (let at = 0; at + 3 <= bytes.length; at++) {
    const key = bytes.readUIntBE(at, 3);
    previous[at] = positions.get(key) ?? -1;
    positions.set(key, at);
  }

  // Work backwards so each choice includes the exact cost of its suffix.
  const costs = new Uint32Array(bytes.length + 1);
  const lengths = new Uint8Array(bytes.length);
  const distances = new Uint16Array(bytes.length);
  for (let at = bytes.length - 1; at >= 0; at--) {
    const available = bytes.length - at;
    let best = Infinity;
    for (let length = Math.min(31, available); length > 0; length--) {
      const cost = 1 + length + costs[at + length];
      if (cost >= best) continue;
      best = cost;
      lengths[at] = length;
    }

    // A distance in either encoding costs the same for all lengths. The
    // longest match for that encoding lets us try every shorter prefix.
    const longLimit = Math.min(130, available);
    const shortLimit = Math.min(shortMaxLength, available);
    const nearLimit = Math.min(nearMaxLength, available);
    let longLength = 0;
    let longDistance = 0;
    let shortLength = 0;
    let shortDistance = 0;
    let nearLength = 0;
    let nearDistance = 0;
    for (let prior = previous[at]; prior >= 0; prior = previous[prior]) {
      const distance = at - prior;
      if (distance > 0xffff) break;
      if (longLength === longLimit &&
          (distance > shortMaxDistance || shortLength === shortLimit) &&
          (distance > nearMaxDistance || nearLength === nearLimit)) break;
      let length = 3;
      while (length < longLimit && bytes[prior + length] === bytes[at + length]) length++;
      if (length > longLength) {
        longLength = length;
        longDistance = distance;
      }
      if (distance <= shortMaxDistance && Math.min(length, shortLimit) > shortLength) {
        shortLength = Math.min(length, shortLimit);
        shortDistance = distance;
      }
      if (distance <= nearMaxDistance && Math.min(length, nearLimit) > nearLength) {
        nearLength = Math.min(length, nearLimit);
        nearDistance = distance;
      }
    }
    for (let length = longLength; length > Math.max(2, shortLength, nearLength); length--) {
      const cost = 3 + costs[at + length];
      if (cost >= best) continue;
      best = cost;
      lengths[at] = length;
      distances[at] = longDistance;
    }
    for (let length = nearLength; length > Math.max(2, shortLength); length--) {
      const cost = 2 + costs[at + length];
      if (cost >= best) continue;
      best = cost;
      lengths[at] = length;
      distances[at] = nearDistance;
    }
    for (let length = shortLength; length >= 3; length--) {
      const cost = 2 + costs[at + length];
      if (cost >= best) continue;
      best = cost;
      lengths[at] = length;
      distances[at] = shortDistance;
    }
    costs[at] = best;
  }

  const blocks = [];
  for (let at = 0; at < bytes.length; at += lengths[at]) {
    const length = lengths[at];
    const distance = distances[at];
    if (distance === 0) {
      blocks.push(Buffer.from([length]), bytes.subarray(at, at + length));
    } else if (distance <= shortMaxDistance && length <= shortMaxLength) {
      const encodedDistance = distance - 1;
      const control = 0x40 | ((encodedDistance >>> 8) << 3) | (length - 3);
      blocks.push(Buffer.from([control, encodedDistance & 255]));
    } else if (distance <= nearMaxDistance && length <= nearMaxLength) {
      blocks.push(Buffer.from([0x20 + length - 3, distance - 1]));
    } else {
      blocks.push(Buffer.from([0x80 + length - 3, distance & 255, distance >> 8]));
    }
  }
  blocks.push(Buffer.from([0]));
  return Buffer.concat(blocks);
}
