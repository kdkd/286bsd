import { readFileSync } from 'node:fs';

async function run(command, source, input = '') {
  const name = 'seek.c';
  for (const [index, line] of source.entries()) {
    await command((index ? 'append ' : 'write ') + name + ' ' + line, 'at286% ');
  }
  await command('cc ' + name, 'bytes of 80286 code');
  await command(input + './a.out', 'at286% ');
  await command('echo $?', '\r\n0\r\n');
  await command('rm ' + name, 'at286% ');
}

export async function checkSeek(command, bootDisk, cfRoot, splitShell) {
  const services = readFileSync('rootfs/etc/services', 'ascii');
  const stored = cfRoot ? services : services.replace(/\r?\n/g, '\r\n');
  const tail = stored.slice(-650);
  const terminal = splitShell ? tail.replace(/(?<!\r)\n/g, '\r\n') : tail;
  await command('cc -o fdlast /usr/src/usr.bin/fdlast/fdlast.c', 'cc: wrote fdlast');
  await command('./fdlast /etc/services 650', '\r\n' + terminal);
  await command('rm fdlast', 'at286% ');

  await run(command, [
    'int main(void) {char b[8]; int f=open("seek-file", O_RDWR|O_CREAT|O_TRUNC);',
    'if(f<3 || write(f,"abcd",4)!=4 || lseek(f,-2,SEEK_END)!=2) return 1;',
    'if(write(f,"X",1)!=1 || lseek(f,-1,SEEK_CUR)!=2 || read(f,b,2)!=2) return 2;',
    "if(b[0]!='X' || b[1]!='d' || lseek(f,-5,SEEK_CUR)!=-1) return 3;",
    'if(lseek(f,0,SEEK_CUR)!=4 || lseek(f,6,SEEK_SET)!=6 || write(f,"Z",1)!=1) return 4;',
    'if(lseek(f,32767,SEEK_SET)!=32767 || lseek(f,1,SEEK_CUR)!=-1) return 5;',
    'if(lseek(f,0,SEEK_CUR)!=32767 || read(f,b,1)!=0 || write(f,"!",1)!=-1) return 6;',
    'return 0; }',
  ]);
  await command('cat seek-file', '\r\nabXd\0\0Z');

  await run(command, [
    'int main(void) {char b[8]; int f=open("seek-file",O_RDWR),r=open("seek-file",O_RDONLY);',
    'if(lseek(r,3,SEEK_SET)!=3 || ftruncate(f,2) || lseek(r,0,SEEK_CUR)!=3) return 1;',
    'if(read(r,b,1)!=0 || ftruncate(f,6) || ftruncate(f,512)!=-1) return 2;',
    'if(ftruncate(r,1)!=-1 || ftruncate(f,-1)!=-1 || lseek(f,0,7)!=-1) return 3;',
    'if(read(r,b,8)!=3 || b[0] || b[1] || b[2]) return 4;',
    'if(lseek(r,0,SEEK_SET)!=0 || read(r,b,2)!=2) return 5;',
    "if(b[0]!='a' || b[1]!='b') return 6; return 0; }",
  ]);
  await run(command, [
    'int main(void) {int f=open("seek-file",O_WRONLY|O_APPEND),n=open("/dev/null",O_WRONLY);',
    'if(lseek(0,0,SEEK_SET)!=-1 || lseek(n,0,SEEK_SET)!=-1 || ftruncate(n,0)!=-1) return 1;',
    'if(lseek(f,0,SEEK_SET)!=0 || write(f,"!",1)!=1 || lseek(f,0,SEEK_CUR)!=7) return 2;',
    'return 0; }',
  ], 'echo buffered | ');
  await command('cat seek-file', '\r\nab\0\0\0\0!');
  await command('rm seek-file', 'at286% ');

  if (bootDisk) {
    // The disk format uses an unsigned length, even when seek's result
    // type cannot represent a position at the very end of the file.
    const source = 'docs/command-tour.md';
    const large = readFileSync(source, 'ascii').replace(/\r?\n/g, '\r\n');
    await run(command, [
      'int main(void) {char b[8]; int n,f=open("/usr/src/' + source + '",O_RDONLY);',
      'if(f<0 || lseek(f,0,SEEK_END)!=-1 || ftruncate(f,0)!=-1) return 1;',
      'if(lseek(f,-32768,SEEK_END)!=' + (large.length - 32768) + ') return 2;',
      'if(lseek(f,32767,SEEK_SET)!=32767) return 3; n=read(f,b,8);',
      'if(lseek(f,0,SEEK_CUR)!=-1 || lseek(f,-1,SEEK_SET)!=-1) return 4;',
      'if(n<1 || lseek(f,-n,SEEK_CUR)!=32767) return 5; return 0; }',
    ]);
  }
  console.log('Passed: native seek, independent offsets, zero-filled growth, and truncate.');
}
