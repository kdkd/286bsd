function zCharacters(message) {
  const punctuation = ' \n0123456789.,!?_#\'"/\\-:()';
  return [...message].flatMap((char) => {
    const byte = char.charCodeAt(0);
    if (char === ' ') return [0];
    if (char >= 'a' && char <= 'z') return [byte - 97 + 6];
    if (char >= 'A' && char <= 'Z') return [4, byte - 65 + 6];
    const index = punctuation.indexOf(char);
    if (index >= 0) return [5, index + 6];
    return [5, 6, byte >> 5, byte & 31];
  });
}

function zText(symbols) {
  const padded = [...symbols];
  while (padded.length % 3) padded.push(5);
  const bytes = Buffer.alloc(padded.length * 2 / 3);
  for (let index = 0; index < padded.length; index += 3) {
    const word = (padded[index] << 10) | (padded[index + 1] << 5) | padded[index + 2];
    bytes.writeUInt16BE(word | (index + 3 === padded.length ? 0x8000 : 0), index * 2 / 3);
  }
  return bytes;
}

export const storyTitle = 'Midnight Shift';
export const storyLine = 'The relay clicks. A signal arrives @ 00:00.';
export const storySignal = 'Channel 7. Outside temperature -42 F.';

export function makeZStory(large = false) {
  const story = Buffer.alloc(large ? 0x16020 : 2048);
  const entry = large ? 0x4100 : 0x400;
  const textAddress = large ? 0x11000 : 0x600;
  const abbreviationAddress = large ? 0x11200 : 0x680;
  const abbreviationTable = 0x280;
  const wordAddress = textAddress / 2;
  if (large) {
    for (let index = 0x350; index < story.length; index++) story[index] = (index * 13) & 255;
  }
  Buffer.concat([
    Buffer.of(0xb2), zText(zCharacters(storyTitle + '\n')),
    Buffer.of(0x90, 0, 0xc4, 0xb0, 0xb0),  // Taken short branch on true.
    Buffer.of(0x80, 0, 7, 0x80, 0),         // Untaken long branch.
    Buffer.of(0x90, 7, 0x44, 0xb0, 0xb0),  // Taken short branch on false.
    Buffer.of(0x8c, 0, 6, 0x8c, 0, 7, 0xb0, 0x90, 0, 0xbf, 0xfa),  // Backward branch to the second jump.
    Buffer.of(0xad, 16, 0xbb),  // The first global holds the packed text address.
    Buffer.of(0x16, 7, 6, 19, 0x35, 0, 19, 0, 0x14, 5, 3, 0),  // Compute -42 and 8.
    Buffer.of(0x0d, 0, 7),  // Store indirectly to the top word without pushing.
    Buffer.of(0xb2), zText(zCharacters('Channel ')),
    Buffer.of(0xe6, 0xbf, 0),
    Buffer.of(0xb2), zText(zCharacters('. Outside temperature ')),
    Buffer.of(0x2d, 17, 0, 0xe6, 0xbf, 17),  // Move the popped value into a global.
    Buffer.of(0xe5, 0x7f, 32, 0x0d, 18, 70, 0xe5, 0xbf, 18,
      0xe5, 0x7f, 46, 0xe5, 0x7f, 13, 0xba),
  ]).copy(story, entry);
  zText([1, 0, 0, ...zCharacters('A signal arrives @ 00:00.')]).copy(story, textAddress);
  zText(zCharacters('The relay clicks.')).copy(story, abbreviationAddress);
  story.writeUInt16BE(abbreviationAddress / 2, abbreviationTable);
  story.writeUInt16BE(wordAddress, 0xa0);

  story[0] = 3;
  story.writeUInt16BE(42, 2);
  story.writeUInt16BE(entry, 4);
  story.writeUInt16BE(entry, 6);
  story.writeUInt16BE(0x40, 8);
  story.writeUInt16BE(0x48, 10);
  story.writeUInt16BE(0xa0, 12);
  story.writeUInt16BE(0x340, 14);
  story.write('261207', 18, 'ascii');
  story.writeUInt16BE(abbreviationTable, 24);
  story.writeUInt16BE(story.length / 2, 26);
  story[0x41] = 4;  // Word length in the empty dictionary.
  story.writeUInt16BE(0x90, 0x8d);  // Empty property list for object 1.
  const checksum = story.subarray(64).reduce((total, byte) => (total + byte) & 65535, 0);
  story.writeUInt16BE(checksum, 28);
  return story;
}
