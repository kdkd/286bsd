import assert from 'node:assert/strict';

export async function checkLoginProfile(command, client) {
  assert.match(client.terminal, /\r\nlogged in with profile\r\n/);
  await command('env', '\r\nPATH=/spool\r\n', client);
  const restarted = await command('fault', 'user task faulted', client);
  assert.doesNotMatch(restarted, /logged in with profile/);
  await command('env', '\r\nPATH=/bin:/sbin:/usr/bin:/usr/sbin:/home/guest/bin:/usr/local/bin\r\n', client);
  console.log('Passed: a Telnet login reads its private .profile once.');
}

export async function checkNativeTerminal({ command, consoleCommand, tcp, waitFor, guest, games, splitShell }) {
  await command('cc -o /tmp/ttysize /usr/src/usr.bin/ttysize/ttysize.c', 'cc: wrote /tmp/ttysize');
  await consoleCommand('/tmp/ttysize', '\r\n25 80\r\n');
  await command('/tmp/ttysize', '\r\n31 111\r\n');
  await command('/tmp/ttysize', '\r\n24 80\r\n', games);
  await command('/tmp/ttysize | cat', '\r\n31 111\r\n');
  if (splitShell) {
    await consoleCommand('srcmount', 'Mounted read-only /usr/src overlay');
    await command('cc -o /spool/tput-test /usr/src/ports/extra/tput.c', 'cc: wrote /spool/tput-test');
    await command('/spool/tput-test lines', '\r\n31\r\n');
    await command('/spool/tput-test cm 2 5', '\r\n\x1b[3;6Hat286% ');
    const dumb = await command('/spool/tput-test -T dumb cl', 'at286% ');
    assert.ok(!dumb.includes('\x1b'), dumb);
    await command('echo $?', '\r\n1\r\n');
  }

  guest.terminal = '';
  tcp(guest, 24, Buffer.from('/tmp/ttysize -w\r\n'));
  await waitFor('native terminal program waiting', () => guest.terminal.includes('\r\n31 111\r\n'));
  tcp(guest, 24, Buffer.from([255, 250, 31, 2, 0, 1, 44, 255, 240]));
  tcp(guest, 24, Buffer.from('r'));
  await waitFor('native window size after resize', () => guest.terminal.includes('\r\n300 512\r\n'));
  tcp(guest, 24, Buffer.from('q'));
  await waitFor('native terminal program exit', () => guest.terminal.endsWith('at286% '));
  if (splitShell) {
    await command('/spool/tput-test co | cat', '\r\n512\r\n');
    await command('/spool/tput-test li', '\r\n300\r\n');
    await command('rm /spool/tput-test', 'at286% ');
    console.log('Passed: tput sends exact cursor bytes and reports resized Telnet dimensions through a pipe.');
  }
  await command('rm /tmp/ttysize', 'at286% ');

  await command('write ttyfds.c int main(void){char w[10]; int a=isatty(0),b=isatty(1),c=isatty(2);', 'at286% ');
  await command('append ttyfds.c w[0]=37; w[9]=39; int f=open("/dev/null",0);', 'at286% ');
  await command('append ttyfds.c if(f<3 || isatty(f) || isatty(-1) || ioctl(f,TIOCGWINSZ,w)!=-1) return 9;', 'at286% ');
  await command('append ttyfds.c if(ioctl(0,TIOCGWINSZ,&w[1])!=a-1) return 10;', 'at286% ');
  await command('append ttyfds.c if(ioctl(1,TIOCGWINSZ,&w[1])!=b-1 || ioctl(2,0,w)!=-1) return 11;', 'at286% ');
  await command('append ttyfds.c if(ioctl(2,TIOCGWINSZ,&w[1]) || w[0]!=37 || w[9]!=39) return 12;', 'at286% ');
  await command('append ttyfds.c if(w[5] || w[6] || w[7] || w[8]) return 13; return a+2*b+4*c; }', 'at286% ');
  await command('cc ttyfds.c', 'bytes of 80286 code');
  await command('./a.out', 'at286% ');
  await command('echo $?', '\r\n7\r\n');
  await command('echo input | ./a.out', 'at286% ');
  await command('echo $?', '\r\n6\r\n');
  await command('./a.out > /dev/null', 'at286% ');
  await command('echo $?', '\r\n5\r\n');
  await command('rm ttyfds.c', 'at286% ');
  tcp(guest, 24, Buffer.from([255, 250, 31, 0, 111, 0, 31, 255, 240]));
  await command('stty size', '\r\n31 111\r\n');
  if (splitShell) {
    const program = [
      '#include <sys/stat.h>',
      '#include <sys/ioctl.h>',
      'int main(void){char b[8]; int s[3]; int f,g;',
      'f=open("/dev/tty",O_RDWR); if(f<3 || !isatty(f)) return 31;',
      'if(stat("/dev/tty",s) || (s[0]&S_IFMT)!=S_IFCHR || fstat(f,s) || (s[0]&S_IFMT)!=S_IFCHR) return 32;',
      'if(ioctl(f,TIOCGWINSZ,b) || b[0]!=31 || b[2]!=111 || lseek(f,0,SEEK_SET)!=-1) return 33;',
      'if(read(0,b,1)!=1 || b[0]!=70 || isatty(0) || isatty(1)) return 34;',
      'g=dup(f); if(g<3 || close(f) || dup2(g,0) || !isatty(0)) return 35;',
      'if(write(g,"tty-ready\\r\\n",11)!=11 || getchar()!=90) return 36;',
      'puts("captured-only"); if(write(g,"tty-result\\r\\n",12)!=12) return 37; return close(g);}',
    ];
    for (const [index, line] of program.entries()) {
      await command((index ? 'append ' : 'write ') + '/spool/devtty.c ' + line, 'at286% ');
    }
    await command('cc /spool/devtty.c', 'bytes of 80286 code');
    await command('write /spool/tty-input File', 'at286% ');
    guest.terminal = '';
    tcp(guest, 24, Buffer.from('./a.out < /spool/tty-input > /spool/tty-output\r\n'));
    await waitFor('controlling terminal output bypasses capture', () => guest.terminal.includes('tty-ready\r\n'));
    tcp(guest, 24, Buffer.from('Z'));
    await waitFor('controlling terminal input reaches duplicated stdin', () =>
      guest.terminal.includes('tty-result\r\n') && guest.terminal.endsWith('at286% '));
    assert.ok(!guest.terminal.includes('captured-only'), guest.terminal);
    await command('echo $?', '\r\n0\r\n');
    await command('cat /spool/tty-output', '\r\ncaptured-only\r\n');
    for (const file of ['devtty.c', 'tty-input', 'tty-output']) await command('rm /spool/' + file, 'at286% ');
    console.log('Passed: /dev/tty remains interactive through input and output redirection and descriptor duplication.');
  }
  console.log('Passed: native terminal descriptors, window sizes, and live Telnet resize.');
}
