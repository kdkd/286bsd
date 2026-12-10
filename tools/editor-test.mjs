import assert from 'node:assert/strict';

export async function checkScreenEditor({ command, tcp, waitFor, guest, games, splitShell }) {
  guest.terminal = '';
  tcp(guest, 24, Buffer.from([255, 250, 31, 0, 32, 0, 5, 255, 240]));
  tcp(guest, 24, Buffer.from('edit /tmp/screen\r\n'));
  await waitFor('screen editor at negotiated size', () =>
    guest.terminal.includes('\x1b[5;1HCtrl-W Save  Ctrl-X Exit'));
  tcp(guest, 24, Buffer.from('first\r\nsecond\r\nthird\r\nfourth\r\nfifth\r\nsixth'));
  await waitFor('screen editor vertical scroll', () =>
    guest.terminal.includes('third\x1b[K\r\nfourth\x1b[K\r\nfifth\x1b[K\r\n') &&
    guest.terminal.includes('\x1b[4;1Hsixth\x1b[K'));
  tcp(guest, 24, Buffer.from('\x1b[H\x7f+\x17'));
  await waitFor('screen editor saved', () => guest.terminal.includes('Saved\x1b[K'));
  tcp(guest, 24, Buffer.from('!\x18'));
  await waitFor('screen editor unsaved changes', () => guest.terminal.includes('Ctrl-X Discard unsaved changes'));
  tcp(guest, 24, Buffer.from([255, 250, 31, 0, 80, 0, 24, 255, 240]));
  await waitFor('screen editor live resize', () => guest.terminal.includes('\x1b[24;1HCtrl-X Discard'));
  tcp(guest, 24, Buffer.from('\x18'));
  await waitFor('screen editor discard', () => guest.terminal.endsWith('at286% '));
  await command('cat /tmp/screen', '\r\nfirst\r\nsecond\r\nthird\r\nfourth\r\nfifth+sixth', games);
  if (splitShell) {
    guest.terminal = '';
    tcp(guest, 24, Buffer.from('edit /tmp/screen\r\n'));
    await waitFor('editor reopened', () => guest.terminal.includes('Ctrl-F Find  Ctrl-N Next'));
    tcp(guest, 24, Buffer.from('\x06third\r'));
    await waitFor('editor search on Telnet', () => guest.terminal.includes('Found\x1b[K') &&
      guest.terminal.endsWith('\x1b[3;1H'));
    tcp(guest, 24, Buffer.from('\x18'));
    await waitFor('editor returned to shell after search', () => guest.terminal.endsWith('at286% '));
    guest.terminal = '';
    tcp(guest, 24, Buffer.from('vi /tmp/screen\r\n'));
    await waitFor('vi opened on Telnet', () => guest.terminal.includes('Normal  i Insert'));
    tcp(guest, 24, Buffer.from('Ivi-\x1b:wq\r\n'));
    await waitFor('vi saved on Telnet', () => guest.terminal.endsWith('at286% '));
    await command('cat /tmp/screen', '\r\nvi-first\r\nsecond\r\nthird\r\nfourth\r\nfifth+sixth', games);
    guest.terminal = '';
    tcp(guest, 24, Buffer.from('edit /tmp/screen\r\n'));
    await waitFor('editor shows cut and paste keys on Telnet', () =>
      guest.terminal.includes('Ctrl-K Cut  Ctrl-U Paste'));
    tcp(guest, 24, Buffer.from('\x15'));
    await waitFor('editor starts with an empty cut buffer', () => guest.terminal.includes('No cut line\x1b[K'));
    tcp(guest, 24, Buffer.from('\x0b'));
    await waitFor('editor cut a line on Telnet', () => guest.terminal.includes('Line cut\x1b[K'));
    tcp(guest, 24, Buffer.from('\x1b[B\x15'));
    await waitFor('editor pasted a line on Telnet', () => guest.terminal.includes('Line pasted\x1b[K'));
    tcp(guest, 24, Buffer.from('\x17\x18'));
    await waitFor('editor saved the moved line', () => guest.terminal.endsWith('at286% '));
    await command('cat /tmp/screen', '\r\nsecond\r\nvi-first\r\nthird\r\nfourth\r\nfifth+sixth', games);
  }
  await command('rm /tmp/screen', 'at286% ');
}

export async function checkEditorCapacity({ command, tcp, waitFor, guest, control, ftpUpload, ftpDownload }) {
  const longLine = 'x'.repeat(506);
  await ftpUpload(control, 32109, 'screen.txt', Buffer.from(longLine + '\nend'), '226 Transfer complete');
  guest.terminal = '';
  tcp(guest, 24, Buffer.from('edit /tmp/screen.txt\r\n'));
  await waitFor('screen editor opened an LF file', () => guest.terminal.includes('Ctrl-W Save  Ctrl-X Exit'));
  tcp(guest, 24, Buffer.from('\x1b[F'));
  await waitFor('screen editor horizontal scroll', () => guest.terminal.endsWith('\x1b[1;79H'));
  tcp(guest, 24, Buffer.from('\r\nz'));
  await waitFor('screen editor file capacity', () => guest.terminal.includes('Buffer full\x1b[K'));
  tcp(guest, 24, Buffer.from('\x17\x18'));
  await waitFor('screen editor saved and quit', () =>
    guest.terminal.includes('Saved\x1b[K') && guest.terminal.endsWith('at286% '));
  assert.equal((await ftpDownload(control, 32110, 'RETR screen.txt')).toString(), longLine + '\n\nend');
  await command('rm /tmp/screen.txt', 'at286% ');
}
