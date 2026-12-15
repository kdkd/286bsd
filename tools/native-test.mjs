import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

export async function startJob(command, line, client) {
  const output = await command(line, 'started PID ', client);
  const match = output.match(/started PID (\d+)/);
  assert.ok(match, output);
  return Number(match[1]);
}

export async function checkWorkingDirectory(command, ...destinations) {
  const prompt = 'at286% ';
  const source = '/spool/cwd-test.c';
  const lines = [
    'int main(int argc,char **argv){char path[64];int fd;',
    'if(getcwd(path,64)==0 || path[1]!=\'t\' || path[4]!=0) return 40;',
    'path[0]=\'Z\'; if(getcwd(path,4)!=0 || path[0]!=\'Z\') return 41;',
    'if(chdir("cwd-dir")!=0 || chdir("payload")!=-1 || chdir("absent")!=-1) return 42;',
    'if(getcwd(path,13)==0 || path[12]!=0) return 43; write(1,path,12); putchar(10);',
    'fd=open("./payload",0); if(fd<0 || read(fd,&path[63],1)!=1 || path[63]!=\'K\') return 44; close(fd);',
    'if(chdir("/usr/include")!=0 || open("unistd.h",0)<0) return 45;',
    'if(chdir("/spool")!=0 || chdir("cwd-test.c")!=-1) return 46;',
    'if(argc==3){if(chdir(argv[1])!=0 || open(argv[2],0)<0) return 47;',
    'if(getcwd(path,64)==0 || path[0]!=\'/\') return 48;',
    'write(1,path,strlen(argv[1])); putchar(10); } return 0;}',
  ];
  await command('mkdir /tmp/cwd-dir', prompt);
  await command('write /tmp/cwd-dir/payload K', prompt);
  for (const [index, line] of lines.entries()) {
    await command((index === 0 ? 'write ' : 'append ') + source + ' ' + line, prompt);
  }
  const cwd = await command('pwd', prompt);
  const original = cwd.match(/\r\n(\/[^\r\n]*)\r\n/)[1];
  await command('cd /tmp', prompt);
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', '\r\n/tmp/cwd-dir\r\n');
  await command('echo $?', '\r\n0\r\n');
  for (const destination of destinations) {
    await command('./a.out ' + destination, '\r\n' + destination.split(' ')[0] + '\r\n');
    await command('echo $?', '\r\n0\r\n');
  }
  await command('pwd', '\r\n/tmp\r\n');
  await command('cd ' + original, prompt);
  await command('rm ' + source, prompt);
  await command('rm /tmp/cwd-dir/payload', prompt);
  await command('rmdir /tmp/cwd-dir', prompt);
  console.log('Passed: native chdir and getcwd handle relative paths, directory validation, and a short buffer.');
}

export async function checkLocalArrays(command) {
  const prompt = 'at286% ';
  const source = '/spool/arrays.c';
  const lines = [
    '#define WIDTH 380',
    'int helper(int n){int words[1+1]; words[0]=70; words[1]=n; return words[0]+words[1];}',
    'int main(void){char bytes[(2*5)-4]; int words[WIDTH-1]; char flags[1<<1]; int refs[3/2];',
    'memset(bytes,0,6); memcpy(&bytes[2],"XY",2); if(bytes[4]) return 2;',
    'flags[0]=1; words[0]=1; words[words[0]]=helper(8)+flags[0]; refs[0]=1;',
    'bytes[words[0]]=words[flags[0]]+1; words[378]=-123;',
    'write(1,&bytes[refs[0]],3); if(sizeof(words)!=758 || words[378]!=-123 || flags[0]!=1) return 1; return 76;}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', '\r\nPXY' + prompt);
  await command('echo $?', '\r\n76\r\n');
  const postfix = [
    'int main(void){int a[3]; char b[2]; int i=1, before;',
    'a[0]=1024; a[1]=73; b[0]=255; b[1]=3;',
    'before=a[i++]--; if(before!=73 || i!=2 || a[1]!=72) return 31;',
    'a[0]++; if(a[0]!=1025 || b[0]++!=255 || b[0]!=0) return 32;',
    'i=1; b[i]--; if(b[1]!=2) return 33; return 80;}',
  ];
  for (const [index, line] of postfix.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n80\r\n');
  console.log('Passed: array post-increment and post-decrement update the element, return its original value, and evaluate an index once.');
  const addresses = [
    'int alias_arg(int n){int *p=&n; p[0]=1050; return n;}',
    'int main(void){char c=0; int n=1; char *p=&c; int *q=&n;',
    'if(read(0,&c,1)!=1 || *p!=90 || c!=90 || alias_arg(0)!=1050) return 1;',
    'q[0]=1947; if(n!=1947) return 2; return 56;}',
  ];
  for (const [index, line] of addresses.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('echo Z | ./a.out', prompt);
  await command('echo $?', '\r\n56\r\n');
  const comparisons = [
    'static char file_bytes[2];',
    'int main(void){char local[2], other[2]; char *p=local; char *q=file_bytes;',
    'if(p!=local || local!=p || p==other || q!=file_bytes || file_bytes!=q) return 1;',
    'p=&local[1]; q=&file_bytes[1]; if(p==local || q==file_bytes) return 2; return 74;}',
  ];
  for (const [index, line] of comparisons.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n74\r\n');
  console.log('Passed: native pointer comparisons use the first element address of local and file-scope arrays.');
  for (const invalid of [
    'char big[767]; int wide[1];',
    'char same[2]; int same[3];',
    'char a[1]; char b[1]; char c[1]; char d[1]; char e[1];',
    'char a[0*2];',
    'char a[32767*32767];',
    'char a[1/0];',
    'int n=1; char a[n+1];',
    'char a[defined(MISSING)+1];',
    'char a[2]; a[1]=;',
    'int a[2]; a[1]=2',
  ]) {
    await command(`write ${source} int main(void){${invalid} return 0;}`, prompt);
    await command('cc ' + source, 'cc: unsupported syntax');
    await command('echo $?', '\r\n1\r\n');
  }
  await command(`write ${source} int main(void){char a[4]; int b[1]; b[1]=90; return 0;}`, prompt);
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n126\r\n');
  await command('rm ' + source, prompt);
  console.log('Passed: native local arrays accept constant bounds, fit four arrays in one frame, and reject invalid lengths and indices.');
}

export async function checkFileArrays(command) {
  const prompt = 'at286% ';
  const source = '/spool/file-arrays.c';
  const scalarBytes = [
    'static unsigned char counter=511; static char blank; static int sentinel=500;',
    'int main(void){unsigned char *p=&counter; int *q=&sentinel;',
    'if(sizeof counter!=1 || sizeof blank!=1 || sizeof sentinel!=2) return 1;',
    'if(counter!=255 || blank || *p!=255 || *q!=500) return 2;',
    'if(counter++!=255 || counter || --counter!=255 || counter!=255) return 3;',
    'if((counter+=2)!=1 || counter--!=1 || counter || ++counter!=1) return 4;',
    'counter=300; if(counter!=44 || sentinel!=500) return 5;',
    '*p=73; *q=600; blank=257;',
    'return counter==73 && sentinel==600 && blank==1 ? 42 : 6;}',
  ];
  for (const [index, line] of scalarBytes.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc -o /spool/array-probe ' + source, 'cc: wrote /spool/array-probe');
  for (let run = 0; run < 2; run++) {
    await command('/spool/array-probe', prompt);
    await command('echo $?', '\r\n42\r\n');
  }
  console.log('Passed: native file-scope byte variables truncate on assignment, wrap on updates, and support addresses and sizeof.');
  const lines = [
    'static const char banner[] = "IB" "M";',
    'static char mark[6] = "AT", exact[2] = "OK";',
    'int words[] = {513, -14, 7 + 9,};',
    'int blank[2], delta = 5, steps = 0;',
    'static int shadow(void){int words[1]={99}; return words[0];}',
    'static int next(int i){steps++; return i;}',
    'static int probe(int i){char *p=mark; int *q=&words[i];',
    'char mini[2]={128,0}; int work[2]={1000,2};',
    'if(sizeof banner!=4 || sizeof words!=6 || sizeof *mark!=1) return 11;',
    "if(banner[i]!='B' || banner[2]!='M' || exact[1]!='K') return 12;",
    'if(words[i]!=-14 || words[2]!=16 || shadow()!=99) return 13;',
    'if(mark[3] || blank[i]) return 14;',
    "mark[i]='B'; words[0]++; words[i]=*q+delta;",
    "if(mark[1]!='B' || *p!='A' || *q!=-9 || words[0]!=514) return 15;",
    'mini[next(0)] |= 127; mark[i] &= 63; work[i] -= 3; words[0] += 1000; words[next(i)] ^= 7;',
    'if(steps!=2 || mini[0]!=255 || mini[1]!=0 || mark[i]!=2 || work[0]!=1000 || work[1]!=-1) return 16;',
    'if(words[0]!=1514 || words[i]!=-16 || words[2]!=16) return 17;',
    'mini[next(0)] <<= 1; mark[i] >>= 1; work[i] *= 3; words[0] /= 2; words[next(i)] %= 7;',
    'if(steps!=4 || mini[0]!=254 || mark[i]!=1 || work[i]!=-3 || words[0]!=757 || words[i]!=-2) return 18;',
    'p[next(0)] <<= 1; *q >>= i; delta <<= 1+i;',
    'if(steps!=5 || mark[0]!=130 || *q!=-1 || (delta >>= i)!=10 || (i <<= 1)!=2) return 19;',
    'return 0;}',
    'int main(void){return probe(1);}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc -o /spool/array-probe ' + source, 'cc: wrote /spool/array-probe');
  for (let run = 0; run < 2; run++) {
    await command('/spool/array-probe', prompt);
    await command('echo $?', '\r\n0\r\n');
  }
  await command('write ' + source + ' int table[256]; int main(void){return sizeof table!=512;}', prompt);
  await command('cc -o /spool/array-probe ' + source, 'cc: wrote /spool/array-probe');
  await command('/spool/array-probe', prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('write ' + source + ' int main(void){int a[1]; int i=1; a[i]>>=2; return 0;}', prompt);
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n126\r\n');
  for (const invalid of [
    'char table[1]="AB"; int main(void){return 0;}',
    'int table[1]={1,2}; int main(void){return 0;}',
    'int table[257]; int main(void){return 0;}',
    'int table[256]; int main(void){puts(""); return 0;}',
    'int main(void){char *table[1]; table[0]|=1; return 0;}',
    'int main(void){char *table[1]; table[0]>>=1; return 0;}',
    'int main(void){int a[1]; int *p=a; p<<=2; return 0;}',
  ]) {
    await command('write ' + source + ' ' + invalid, prompt);
    await command('cc ' + source, 'cc: unsupported syntax or size');
    await command('echo $?', '\r\n1\r\n');
  }
  const compactNames = 'abcdefghijklmnopqrstuvwx'.split('');
  const longNames = Array.from({ length: 8 }, (_, index) => 'fifteenglobal_' + index);
  for (const names of [longNames, compactNames]) {
    for (const [index, name] of names.entries()) {
      await command((index ? 'append ' : 'write ') + source + ` int ${name} = ${index + 1};`, prompt);
    }
    const sum = names.length + 1;
    await command(`append ${source} int main(void){return ${names[0]}+${names.at(-1)}!=${sum};}`, prompt);
    await command('cc -o /spool/array-probe ' + source, 'cc: wrote /spool/array-probe');
    await command('/spool/array-probe', prompt);
    await command('echo $?', '\r\n0\r\n');
  }
  await command(`append ${source} int y;`, prompt);
  const before = await command('cksum /spool/array-probe', prompt);
  const checksum = before.match(/\r\n(\d+ \d+ \/spool\/array-probe)\r\n/)[1];
  await command('cc -o /spool/array-probe ' + source, 'cc: unsupported syntax or size');
  await command('echo $?', '\r\n1\r\n');
  await command('cksum /spool/array-probe', checksum);
  await command('/spool/array-probe', prompt);
  await command('echo $?', '\r\n0\r\n');
  console.log('Passed: native C packs 24 short or eight maximum-length globals and preserves output on overflow.');
  await command('rm ' + source, prompt);
  await command('rm /spool/array-probe', prompt);
  console.log('Passed: local and file-scope arrays support compound updates, evaluate indices once, and keep private data for each execution.');
}

export async function checkPointerHelpers(command) {
  const prompt = 'at286% ';
  const source = '/spool/ptr-test.c';
  const lines = [
    'int edit(char *out,int n){out[0]=65; out[n]=67; out[n+1]=0; return out[n];}',
    'int mix(char *out,char *in){out[1]=in[0]; return edit(out,2);}',
    'int show(int fd,char *out){if(strlen(out)!=3 || strcmp(&out[2],"C")) return -1;',
    'return write(fd,&out[1],2);}',
    'int main(int argc,char **argv){char out[9]; int at=1;',
    'if(mix(&out[at],argv[1])!=67 || mix(&out[5],"k")!=67) return 31;',
    'if(show(1,&out[at])!=2 || show(1,&out[5])!=2) return 32; return 66;}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out B', '\r\nBCkC' + prompt);
  await command('echo $?', '\r\n66\r\n');
  const locals = [
    'int edit(char *p){char *q=&p[1]; *q++=66; p=q--; if(*p) return 0; return *q;}',
    'int main(int argc,char **argv){char b[4]; char *p=b,*q=0; int sum=0;',
    'if(!p || q) return 21; p[0]=65; p[1]=0; p[2]=0;',
    'if(edit(p)!=66) return 22; q=argv[1]; if(write(1,q,1)!=1) return 23;',
    'q=":"; q++; q--; if(write(1,q,1)!=1) return 24;',
    'for(p=b;*p;) sum=sum+*p++;',
    'p=&b[1]; p--; if(write(1,p,2)!=2 || sum!=131) return 25;',
    'p=0; if(p) return 26; return 67;}',
  ];
  for (const [index, line] of locals.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out Z', '\r\nZ:AB' + prompt);
  await command('echo $?', '\r\n67\r\n');
  const returns = [
    'char *part(char *p,int i){return &p[i];}',
    'char *findc(char *p,int ch){while(*p){if(*p==ch)return p; p++;} return 0;}',
    'char *label(int yes){if(yes)return "yes"; return 0;}',
    'int main(void){char b[8]; char *p=part(b,2),*q=label(0);',
    'if(q) return 41; memcpy(p,"ABC",4); q=part(findc(p,67),0);',
    'if(!q || *q!=67 || findc(p,90)) return 42; *q=68;',
    'if(*part(p,1)!=66 || write(1,label(1),3)!=3) return 43;',
    'q=strchr("ABAD",65); if(!q || q[1]!=66 || strchr(p,67)) return 44;',
    'q=strrchr("ABAD",65); if(!q || q[1]!=68 || strrchr(p,67)) return 45;',
    'if(!strchr(p,0) || strchr(p,0)!=strrchr(p,0) || *strchr(p,0)) return 46;',
    'puts(p); return 68;}',
  ];
  for (const [index, line] of returns.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', '\r\nyesABD\r\n');
  await command('echo $?', '\r\n68\r\n');
  const words = [
    'int word_update(int *, char *, int);',
    'int *word_at(int *,int);',
    'int word_update(int *p,char *c,int n){p[n]=p[0]+*c; *p++=1024;',
    '*p=0x4567; return p[n-1];}',
    'int main(void){int a[4]; char b[2]; int *p=a,*q=0; a[0]=300; b[0]=7;',
    'if(word_update(p,b,2)!=307 || *a!=1024 || a[1]!=0x4567) return 51;',
    'p++; ++p; q=word_at(p,1); *q=p[0]+1; if(a[3]!=308 || *word_at(q,0)!=308) return 52;',
    '--p; if(*p!=0x4567) return 53; p--; if(*p!=1024) return 54; return 79;}',
    'int *word_at(int *p,int i){return &p[i];}',
  ];
  for (const [index, line] of words.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n79\r\n');
  const displacements = [
    'static char bytes[300];',
    'int main(void){int words[4]; int *w=words+2; char *p=bytes+160;',
    '*p=7; p=p-129; *p=11; p=p+127; *p=13; p=p-128; *p=17; p=p+0;',
    'if(*p!=17 || bytes[31]!=11 || bytes[158]!=13 || bytes[160]!=7) return 1;',
    'words[0]=0; *w=1000; w=w-1; *w=2000; w=w+2; *w=3000;',
    'if((!words[0])!=1 || (!*w)!=0 || words[1]!=2000 || words[2]!=1000 || words[3]!=3000) return 2;',
    'return 81;}',
  ];
  for (const [index, line] of displacements.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n81\r\n');
  const edits = [
    'int main(void){char b[4]; int a[4]; char *p=b; int *q=a; int i=0, old;',
    'b[0]=70; b[1]=71; a[0]=700; a[1]=-70;',
    'old=p[i++]++; if(old!=70 || i!=1 || b[0]!=71 || b[1]!=71) return 51;',
    'p[1]--; if(b[1]!=70) return 52;',
    'old=q[i]--; if(old!=-70 || a[1]!=-71 || a[0]!=700) return 53;',
    'q[i--]++; if(i || a[1]!=-70 || a[0]!=700) return 54;',
    'return p[i]-- + q[0]++ == 771 && b[0]==70 && a[0]==701 ? 80 : 55;}',
  ];
  for (const [index, line] of edits.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n80\r\n');
  const offsets = [
    'int offset(int n){return n+1;}',
    'int at(int *p,int n){return *(p+n);}',
    'char *skip(char *p,int n){return (p+n);}',
    'int main(void){',
    'int words[4]={2,4,8,16}; int *p=words+1; int *q=p+offset(1);',
    'char *s="abcd"; char *t=skip(s,2);',
    'if (*q!=16 || at(p+1,1)!=16 || *(q-2)!=4) return 1;',
    'if (*(s+2*1)!=99 || *((t-1))!=98 || *(t-2)!=97) return 2;',
    'if (*p+1!=5 || *t-1!=98) return 3;',
    'q=(p+2)-offset(0); if (*q!=8) return 4;',
    '*(q-1)=71; if(words[1]!=71 || *(q-1)!=71) return 5;',
    't=s+1+offset(1); if (*t!=100) return 6;',
    'return 81;}',
  ];
  for (const [index, line] of offsets.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n81\r\n');
  for (const invalid of [
    'int f(int *); int f(char *p){return p[0];} int main(void){return 0;}',
    'int *f(char *); char *f(char *p){return p;} int main(void){return 0;}',
    'int main(void){int a[2]; int *p=a; return p+1;}',
    'int main(void){int a[2]; int *p=a; p=p+; return *p;}',
  ]) {
    await command(`write ${source} ${invalid}`, prompt);
    await command('cc ' + source, 'cc: unsupported syntax');
    await command('echo $?', '\r\n1\r\n');
  }
  console.log('Passed: int pointer locals, parameters and return values scale indices and increments and preserve full words.');
  console.log('Passed: pointer offsets scale byte and word elements and preserve grouped dereference precedence.');
  const args = [
    'int add4(int a,int b,int c,int d){a++; return a+b*2+c*3+d*4;}',
    'int via(int a,int b,int c){return add4(c,b,a,a);}',
    'char *pick(int a,char *p,int b,char *q){if(a==b) return p; return q;}',
    'int main(void){int i,sum=0; char *p=pick(3,"left",3,"right");',
    'if(strcmp(p,"left") || strcmp(pick(1,"left",2,"right"),"right")) return 70;',
    'for(i=0;i<1000;i++) sum=sum+via(1,2,3); if(sum!=15000) return 71; return 69;}',
  ];
  for (const [index, line] of args.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n69\r\n');
  for (const [parameters, actual] of [
    ['int a,int b,int c', '1,2'], ['int a,int b,int c', '1,2,3,4'],
    ['int a,int b,int c,int d,int e,int f', '1,2,3,4,5,6'],
  ]) {
    await command(`write ${source} int f(${parameters}){return a;} int main(void){return f(${actual});}`, prompt);
    await command('cc ' + source, 'cc: unsupported syntax');
    await command('echo $?', '\r\n1\r\n');
  }
  console.log('Passed: native three- and four-argument helper calls preserve values and clean up their stacks.');
  for (const invalid of ['char *p=3;', 'char *p,*p;', 'char *p; int i=0; p=i;']) {
    await command(`write ${source} int main(void){${invalid} return 0;}`, prompt);
    await command('cc ' + source, 'cc: unsupported syntax');
    await command('echo $?', '\r\n1\r\n');
  }
  await command(`write ${source} int f(void){return 0;} int main(void){char *p=f(); return 0;}`, prompt);
  await command('cc ' + source, 'cc: unsupported syntax');
  const helpers = Array.from({ length: 32 }, (_, index) =>
    `int f${index}(void){return ${index};}`);
  const scalarNames = Array.from({ length: 15 }, (_, index) => 'v' + index).join(',');
  const many = ['int f31(void);', ...helpers.slice(0, -1), 'int main(void){char buf[768];',
    `int ${scalarNames}; char *last=&buf[767];`,
    'v0=30; v14=f31()+f3()+f0(); *last=v0+v14;',
    'if (buf[767]!=64 || v14!=34) return 1; puts("wide compiler table"); return *last;}',
    helpers.at(-1)];
  for (const [index, line] of many.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', '\r\nwide compiler table\r\n');
  await command('echo $?', '\r\n64\r\n');
  await command(`write ${source} int main(void){int ${scalarNames},v15,v16; return 0;}`, prompt);
  await command('cc ' + source, 'cc: unsupported syntax');
  await command('echo $?', '\r\n1\r\n');
  const longHelpers = Array.from({ length: 17 }, (_, index) =>
    `int long_function${String(index).padStart(2, '0')}(void){return ${index};}`);
  for (const [index, line] of [...longHelpers, 'int main(void){return 0;}'].entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'cc: unsupported syntax');
  await command('echo $?', '\r\n1\r\n');
  await command('rm ' + source, prompt);
  console.log('Passed: native char pointer locals, parameters, and return values share arrays, arguments, and literals.');
  console.log('Passed: native C builds 32 short-named helpers and sixteen scalar slots, shares the frame with a 768-byte array, and rejects overflow.');
}

export async function checkPrototypes(command) {
  const prompt = 'at286% ';
  const source = '/spool/prototypes.c';
  const lines = [
    'int odd(int); int even(int); char *step(char *); int via(char *); int unused(void);',
    'int fifth(int, int, int, int, char *);',
    'int odd(int n){if(!n) return 0; return even(n-1);}',
    'int main(void){if(odd(11)!=1 || even(11)!=0 || via("ABC")!=67) return 1;',
    'return fifth(1,2,3,4,"<");}',
    'int even(int n){if(!n) return 1; return odd(n-1);}',
    'int via(char *s){return *step(step(s));}',
    'char *step(char *text){return &text[1];}',
    'int fifth(int a,int b,int c,int d,char *s){return a+b+c+d+*s+2;}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n72\r\n');
  await command('write ' + source + ' int main(void){return 74;} int last(void){return 13;}', prompt);
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n74\r\n');
  for (const invalid of [
    'int f(int); int main(void){return f(1);}',
    'int f(char *); int f(int n){return n;} int main(void){return 0;}',
    'char *f(void); int f(void){return 0;} int main(void){return 0;}',
    'int f(int){return 0;} int main(void){return 0;}',
    'int f(void){return 1;} int f(void){return 2;} int main(void){return f();}',
    'int main(void){return 1;} int main(void){return 2;}',
    'int f(void){return 1;}',
  ]) {
    await command('write ' + source + ' ' + invalid, prompt);
    await command('cc ' + source, 'cc: unsupported syntax');
    await command('echo $?', '\r\n1\r\n');
  }
  await command('rm ' + source, prompt);
  console.log('Passed: native C resolves prototypes and mutual recursion across main and rejects duplicate or unresolved functions.');
}

export async function checkForLoops(command, splitShell) {
  const prompt = 'at286% ';
  const source = '/spool/loops.c';
  const lines = [
    'int main(void){int i,j,sum=0;',
    'for(i=0;i<0;i++){return 1;} if(i!=0) return 2;',
    'for(i=1;i<9;i++){if(i==3) continue; if(i==7) break; sum=sum+i;} if(i!=7) return 3;',
    'for(j=3;j>=0;j--){for(i=0;i<4;i=i+1){if(i==1) continue; if(i==3) break; sum=sum+j;}}',
    'for(;sum<33;){sum++;} for(;;){if(j==1) break; j++;}',
    'for(i=0;;i++){if(i==2) break;} if(sum+i+j!=36) return 4;',
    ...(splitShell ? ['for(i=0,j=i+8;i<3;i++, j--); if(i!=3 || j!=5) return 5;'] : []),
    'return 36;}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n36\r\n');
  const invalidLoops = ['for(i=0;i<3;i+){}'];
  if (splitShell) invalidLoops.push('for(i=0,;i<3;i++);');
  for (const invalid of invalidLoops) {
    await command(`write ${source} int main(void){int i;${invalid} return 1;}`, prompt);
    await command('cc ' + source, 'cc: unsupported syntax');
    await command('echo $?', '\r\n1\r\n');
  }
  await command('rm ' + source, prompt);
  console.log('Passed: native for clauses, nested break and continue, and local increment and decrement.');
}

export async function checkDoWhile(command) {
  const prompt = 'at286% ';
  const source = '/spool/do.c';
  const lines = [
    'int main(void){int i=0,total=0;',
    'do {i++; if(i==3) continue; total+=i;} while(i<3);',
    'do {total+=3; if(total==6) break;} while(1);',
    'do total+=20; while(0 && (total=100));',
    'while(i<5){do {i++; if(i==4) continue; break;} while(i<5); continue;}',
    'return total+i;}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n31\r\n');
  for (const invalid of ['do {} return 1;', 'do {} while(0) return 1;', 'do {} while() ; return 1;']) {
    await command(`write ${source} int main(void){${invalid}}`, prompt);
    await command('cc ' + source, 'cc: unsupported syntax');
    await command('echo $?', '\r\n1\r\n');
  }
  await command('rm ' + source, prompt);
  console.log('Passed: native do-while runs before its test and preserves nested break, continue, and short-circuit evaluation.');
}

export async function checkPrefixBumps(command) {
  const prompt = 'at286% ';
  const source = '/spool/pre-inc.c';
  const lines = [
    'int g=10; int main(void){int i=1,j=0;',
    '++i; j=--i + ++g; for(++i;i<4;++i, --g);',
    'if(i!=4 || g!=9 || j!=12) return 2;',
    'return ++i + --g + j;}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n25\r\n');
  for (const invalid of ['--1', '++missing', '++i++']) {
    await command(`write ${source} int main(void){int i=1;return ${invalid};}`, prompt);
    await command('cc ' + source, 'cc: unsupported syntax');
    await command('echo $?', '\r\n1\r\n');
  }
  const arrayLines = [
    'int g[3]={3,40,5}; int main(void){unsigned char a[4]={254,0,7,3}; int i=0,j=1;',
    'if(++a[i++]!=255 || i!=1 || ++a[0]!=0 || a[0]!=0) return 1;',
    'if(--a[i]!=255 || a[1]!=255 || ++g[j++]!=41 || j!=2) return 2;',
    '--g[0]; for(++g[2];g[2]<8;++g[2]);',
    'if(g[0]!=2 || g[2]!=8 || a[2]--!=7 || a[2]!=6) return 3;',
    'return 23;}',
  ];
  for (const [index, line] of arrayLines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n23\r\n');
  for (const invalid of ['++a', '++a[0]++']) {
    await command(`write ${source} int main(void){int a[2];return ${invalid};}`, prompt);
    await command('cc ' + source, 'cc: unsupported syntax');
    await command('echo $?', '\r\n1\r\n');
  }
  await command('rm ' + source, prompt);
  console.log('Passed: native prefix increment and decrement update scalars and array elements, evaluate indices once, and return their new values.');
}

export async function checkVoidHelpers(command) {
  const prompt = 'at286% ';
  const source = '/spool/void-func.c';
  const lines = [
    'static void remember(int); static void announce(char *);',
    'int seen=0;',
    'static void remember(int n){if(n<0) return; seen=n;}',
    'int main(void){remember(43); remember(-1); announce("void works"); return seen;}',
    'static void announce(char *message){puts(message);}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', '\r\nvoid works\r\n');
  await command('echo $?', '\r\n43\r\n');
  for (const invalid of [
    'void helper(void){return 3;} int main(void){helper();return 0;}',
    'void helper(void){} int main(void){return helper();}',
    'void helper(void); int helper(void){return 3;} int main(void){return helper();}',
    'void main(void){}',
  ]) {
    await command('write ' + source + ' ' + invalid, prompt);
    await command('cc ' + source, 'cc: unsupported syntax');
    await command('echo $?', '\r\n1\r\n');
  }
  await command('rm ' + source, prompt);
  console.log('Passed: native void helpers use prototypes, return without a value, and reject incompatible types or expression use.');
}

export async function checkTernary(command) {
  const prompt = 'at286% ';
  const source = '/spool/ternary.c';
  const lines = [
    'static int seen; int mark(int n){seen+=n; return n;}',
    'int main(void){int a,b,c,i=0;',
    'a=0 || 1 ? mark(3) : mark(100); b=0 ? mark(70) : mark(4);',
    'c=0 ? 9 : 1 ? 5 : 8; if(a==3 ? b!=4 : 1) return 1;',
    'if(0 ? 1 : 1 ? 1 : 0) c++; for(;i<2 ? 1 : 0;i++) c++;',
    'return seen==7 ? a+b+c+15 : 9;}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', prompt);
  await command('echo $?', '\r\n30\r\n');
  const pointers = [
    'static int seen; char *pick(int n){seen+=n; return n ? "yes" : "no";}',
    'int main(void){int a[1]; int b[1]; int *p=0 ? a : b; char *s;',
    'a[0]=9; b[0]=21; s=seen ? pick(99) : 1 ? pick(2) : pick(50);',
    '*p = *s ? *p + 1 : 3;',
    'fputs(seen==2 ? s : "wrong",stdout); puts("?");',
    'if(*p!=22 || *s!=121 || seen!=2) return 1; return 30;}',
  ];
  for (const [index, line] of pointers.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out', '\r\nyes?\r\n');
  await command('echo $?', '\r\n30\r\n');
  for (const invalid of ['1 ? 2', '1 ? : 3', '1 ? 2 :']) {
    await command(`write ${source} int main(void){return ${invalid};}`, prompt);
    await command('cc ' + source, 'cc: unsupported syntax');
    await command('echo $?', '\r\n1\r\n');
  }
  await command('write ' + source + ' int main(void){int a[1]; char *p=1 ? a : "wrong"; return 0;}', prompt);
  await command('cc ' + source, 'cc: unsupported syntax');
  await command('echo $?', '\r\n1\r\n');
  await command('rm ' + source, prompt);
  console.log('Passed: native C evaluates one integer or pointer ternary arm, supports nesting, and preserves dereference precedence.');
}

export async function checkFileStatus(command, fatFile) {
  const prompt = 'at286% ';
  const source = '/spool/stat-test.c';
  const lines = [
    '#include <sys/dirent.h>',
    '#include <sys/stat.h>',
    'int main(int argc,char **argv){int s[3];int b[64];int base[2];int d,n,k,i,found;',
    'if(stat("/spool",s) || s[0]!=(S_IFDIR|0555) || s[1] || s[2]) return 30;',
    'if(stat("/usr/include",s) || s[0]!=(S_IFDIR|0555)) return 31;',
    'if(stat("/etc/hosts",s) || s[0]!=S_IFREG || s[1]<1 || s[2]) return 32;',
    'd=open("/etc",0); if(d<3) return 43; found=0;',
    'while((n=getdirentries(d,b,128,base))>0){k=0; while(k<n){i=k/2;',
    'if(b[i+2]<12 || b[i+2]%4) return 44; if(!strcmp(&b[i+4],"passwd")) found++; k+=b[i+2];}}',
    'if(n<0 || found!=1 || close(d)) return 45;',
    'if(fstat(2,s) || s[0]!=S_IFCHR || s[1] || s[2]) return 33;',
    'if(stat("/dev/null",s) || s[0]!=S_IFCHR) return 34;',
    'd=open("/tmp/stat-live",O_RDWR|O_CREAT|O_TRUNC); if(d<3 || write(d,"ram",3)!=3) return 35;',
    'if(fstat(d,s) || s[0]!=S_IFREG || s[1]!=3 || s[2]) return 36; close(d);',
    'd=open("/spool/stat-live",O_RDWR|O_CREAT|O_TRUNC); if(d<3 || write(d,"disk",4)!=4) return 37;',
    'if(fstat(d,s) || s[1]!=4 || ftruncate(d,2) || fstat(d,s) || s[1]!=2) return 38; close(d);',
    'if(stat("/spool/stat-live",s) || s[0]!=S_IFREG || s[1]!=2 || s[2]) return 39;',
    's[0]=123; if(stat("/missing",s)!=-1 || fstat(15,s)!=-1 || s[0]!=123) return 40;',
    'if(argc==2){if(stat(argv[1],s) || s[0]!=(S_IFREG|0555) || s[1]!=4464 || s[2]!=1) return 41;',
    'd=open(argv[1],0); if(d<3 || fstat(d,s) || s[0]!=(S_IFREG|0555) || s[1]!=4464 || s[2]!=1) return 42;',
    'if(close(d) || open(argv[1],O_WRONLY)>=0) return 46;} return 0;}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc ' + source, 'bytes of 80286 code');
  await command('./a.out' + (fatFile ? ' ' + fatFile : ''), prompt);
  await command('echo $?', '\r\n0\r\n');
  for (const file of [source, '/spool/stat-live', '/tmp/stat-live']) await command('rm ' + file, prompt);
  console.log('Passed: native stat, fstat and getdirentries report file metadata and fixed directory contents.');
}

export async function checkSourceDirectories(command) {
  const prompt = 'at286% ';
  const source = '/usr/catalog-test.c';
  const program = '/usr/catalog-test';
  await command('test ! -e /usr/local && mkdir -p /usr/local/bin', prompt);
  await command('echo $?', '\r\n0\r\n');
  const lines = [
    '#include <sys/dirent.h>',
    'int matches(char *path,char *name){int b[24],base[2];int fd,n,k,i,count=0;',
    'fd=open(path,0); if(fd<0) return -1;',
    'while((n=getdirentries(fd,b,sizeof(b),base))>0){k=0; while(k<n){i=k/2;',
    'if(b[i+2]<12 || b[i+2]%4 || b[i+2]>n-k) return -1;',
    'if(!strcmp(&b[i+4],name)) count++; k+=b[i+2];}}',
    'if(close(fd) || n<0) return -1; return count;}',
    'int main(void){',
    'if(matches("/usr","include")!=1 || matches("/usr","www")!=1 || matches("/usr","local")!=1) return 1;',
    'if(matches("/usr/bin","expr")!=1 || matches("/usr/bin","tr")!=1) return 2;',
    'if(matches("/usr/src/examples/autoconf","configure.in")!=1) return 3;',
    'if(matches("/var/db","locate.database")!=1 || matches("/etc","passwd")!=1) return 4;',
    'return 0;}',
  ];
  for (const [index, line] of lines.entries()) {
    await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
  }
  await command('cc -o ' + program + ' ' + source, 'cc: wrote ' + program);
  await command(program, prompt);
  await command('echo $?', '\r\n0\r\n');
  await command('rm ' + source + ' ' + program, prompt);
  await command('rmdir /usr/local/bin /usr/local', prompt);
  await command('echo $?', '\r\n0\r\n');
  console.log('Verified directory streams across the root, /usr files, and the read-only CF catalog.');
}

export async function checkNameMutation(command, spoolDirectories) {
  const prompt = 'at286% ';
  const source = '/spool/name-test.c';
  for (const root of spoolDirectories ? ['/tmp', '/spool'] : ['/tmp']) {
    const directory = root + '/native-dir';
    const file = directory + '/file';
    const lines = [
      '#include <sys/stat.h>',
      '#include <unistd.h>',
      'int main(void){char b[1]; int old,newfd;',
      `if(mkdir("${directory}/",0777) || mkdir("${directory}",0777)!=-1) return 50;`,
      `if(mkdir("${directory}/missing/child",0777)!=-1 || unlink("${directory}")!=-1) return 51;`,
      `old=open("${file}",O_RDWR|O_CREAT|O_EXCL); if(old<3 || write(old,"old",3)!=3) return 52;`,
      `if(unlink("${file}/")!=-1 || unlink("${file}/.")!=-1 || rmdir("${directory}/.")!=-1) return 53;`,
      `if(rmdir("${directory}")!=-1 || unlink("${file}") || open("${file}",O_RDONLY)!=-1) return 54;`,
      `newfd=open("${file}",O_WRONLY|O_CREAT|O_EXCL); if(newfd<3 || write(newfd,"new",3)!=3) return 55;`,
      "if(lseek(old,0,SEEK_SET) || read(old,b,1)!=1 || b[0]!='o') return 56; close(old); close(newfd);",
      `if(unlink("${file}") || rmdir("${directory}/")) return 57;`,
      'if(unlink("/etc/hosts")!=-1 || mkdir("/etc/new-dir",0777)!=-1 || rmdir("/")!=-1) return 58; return 0;}',
    ];
    for (const [index, line] of lines.entries()) {
      await command((index ? 'append ' : 'write ') + source + ' ' + line, prompt);
    }
    await command('cc ' + source, 'bytes of 80286 code');
    await command('./a.out', prompt);
    await command('echo $?', '\r\n0\r\n');
  }
  await command('rm ' + source, prompt);
  console.log('Passed: native mkdir, rmdir and unlink preserve open files and reject invalid removal targets.');
}

export async function checkDescriptors(command, guest, games, splitShell, cfRoot) {
  const stock = readFileSync('rootfs/etc/services', 'ascii');
  const services = cfRoot && !splitShell ? stock : stock.replace(/\r?\n/g, '\r\n');
  await command('cc -o /tmp/fdcat /usr/src/usr.bin/fdcat/fdcat.c', 'cc: wrote /tmp/fdcat');
  await command('/tmp/fdcat /etc/services', '\r\n' + services);
  await command('write fd-private private bytes', 'at286% ');
  await command('write /tmp/fd-shared shared bytes', 'at286% ');
  await command('/tmp/fdcat ./fd-private ../../tmp//fd-shared', '\r\nprivate bytes\r\nshared bytes\r\n');
  await command('/tmp/fdcat /home/guest/fd-private', 'fdcat: cannot open', games);
  await command('echo $?', '\r\n1\r\n', games);
  await command('echo from stdin | /tmp/fdcat /dev/null -', '\r\nfrom stdin\r\n');
  if (splitShell) {
    await command('write /tmp/fddev.c int main(void){char b[2]; int n;', 'at286% ');
    await command('append /tmp/fddev.c if(isatty(0)) return 52; b[0]=1; b[1]=1;', 'at286% ');
    await command('append /tmp/fddev.c n=read(0,b,2); if(!n) return 51;', 'at286% ');
    await command('append /tmp/fddev.c return n==2 && !b[0] && !b[1] ? 50 : 1;}', 'at286% ');
    await command('cc -o /tmp/fddev /tmp/fddev.c', 'cc: wrote /tmp/fddev');
    for (const [device, status] of [
      ['zero', 50], ['null', 51], ['tty', 52], ['ttyp0', 52], ['ttyv0', 1],
    ]) {
      await command('/tmp/fddev < /dev/' + device, 'at286% ');
      await command('echo $?', '\r\n' + status + '\r\n');
    }
    await command('rm /tmp/fddev /tmp/fddev.c', 'at286% ');
  }
  const original = await command('cksum /lib/crt0.o', ' /lib/crt0.o');
  const checksum = original.match(/\r\n(\d+ \d+) \/lib\/crt0\.o\r\n/);
  assert.ok(checksum, original);
  await command('/tmp/fdcat /lib/crt0.o | cksum', '\r\n' + checksum[1] + (splitShell ? '\r\n' : ' \r\n'));
  const dosSource = process.env.BSD286_DOS_SOURCE;
  if (dosSource || process.env.BSD286_SAVE_MODE === 'write') {
    if (dosSource) await command('srcmount', 'Mounted read-only /usr/src overlay');
    const path = 'freebsd-2.2.8/' + (dosSource ? 'usr.bin/true/true.c' : 'bin/sync/sync.c');
    const source = readFileSync('vendor/' + path, 'ascii').replace(/\r?\n/g, '\r\n');
    await command('/tmp/fdcat /usr/src/' + path, '\r\n' + source);
  }
  await command('write fderr.c int main(void){ write(2,"separate\\r\\n",10); write(1,"onlyout\\r\\n",9); return 0; }', 'at286% ');
  await command('cc fderr.c', 'bytes of 80286 code');
  await command('./a.out | grep onlyout', '\r\nseparate\r\nonlyout\r\n');
  await command('rm fderr.c', 'at286% ');

  await command('write slots.c int main(void){ char c[1];', 'at286% ');
  await command('append slots.c int a=open("/tmp/fd-shared",0),b=open("/tmp/fd-shared",0);', 'at286% ');
  await command('append slots.c int d=open("/dev/null",0),e=open("/dev/null",0);', 'at286% ');
  await command('append slots.c if(a!=3 || b!=4 || d!=5 || e!=6) return 1;', 'at286% ');
  if (splitShell) {
    await command('append slots.c int fd; for(fd=7;fd<10;fd++) if(open("/dev/null",0)!=fd) return 1;', 'at286% ');
  }
  await command('append slots.c if(open("/dev/null",0)!=-1) return 1;', 'at286% ');
  await command('append slots.c if(read(a,c,1)!=1 || read(a,c,1)!=1 || read(b,c,1)!=1 || c[0]!=\'s\') return 2;', 'at286% ');
  await command('append slots.c if(close(b)!=0 || open("/dev/null",0)!=4) return 3; return 0; }', 'at286% ');
  await command('cc slots.c', 'bytes of 80286 code');
  await command('./a.out', 'at286% ');
  await command('echo $?', '\r\n0\r\n');
  await command('rm slots.c', 'at286% ');

  await command('write fdtest.c int main(void){ int a=open("/tmp/fd-shared",0);', 'at286% ');
  await command('append fdtest.c sleep(3); char b[12]; int n=read(a,b,12);', 'at286% ');
  await command('append fdtest.c close(a); if(read(a,b,12)!=-1) return 1;', 'at286% ');
  await command('append fdtest.c write(1,b,n); return n; }', 'at286% ');
  await command('cc fdtest.c', 'bytes of 80286 code');
  const descriptorJob = await startJob(command, './a.out &');
  await command('jobs', descriptorJob + ' ttyp0 S    ./a.out');
  await command('rm /tmp/fd-shared', 'at286% ', games);
  await command('write /tmp/fd-shared replaced', 'at286% ', games);
  await command('fg ' + descriptorJob, '\r\nshared bytes', guest, 6500);
  await command('echo $?', '\r\n12\r\n');
  for (const file of ['fd-private', 'fdtest.c', '/tmp/fd-shared', '/tmp/fdcat']) {
    await command('rm ' + file, 'at286% ');
  }
  console.log('Passed: native file reads, byte output, account isolation, and an open file surviving removal.');
}

export async function checkWritableFiles(command, guest, games) {
  await command('cc -o /tmp/fdappend /usr/src/usr.bin/fdappend/fdappend.c', 'cc: wrote /tmp/fdappend');
  await command('mkdir /tmp/fddir', 'at286% ');
  await command('echo first | /tmp/fdappend /tmp/fddir/notes', 'at286% ');
  await command('echo second | /tmp/fdappend /tmp/fddir/notes', 'at286% ', games);
  await command('cat /tmp/fddir/notes', '\r\nfirst\r\nsecond\r\n');
  await command('write bridge.c int main(void){int d=open("/tmp/bridge", O_WRONLY|O_APPEND);', 'at286% ');
  await command('append bridge.c if(d<0 || write(d,"native text\\r\\n",13)!=13) return 1; return 0; }', 'at286% ');
  await command('cc -o fdbridge bridge.c', 'cc: wrote fdbridge');
  await command('write bridge.sh write /tmp/bridge shell text', 'at286% ');
  await command('append bridge.sh ./fdbridge', 'at286% ');
  await command('append bridge.sh cat /tmp/bridge', 'at286% ');
  await command('sh bridge.sh', '\r\nshell text\r\nnative text\r\n');
  for (const file of ['bridge.c', 'fdbridge', 'bridge.sh', '/tmp/bridge']) {
    await command('rm ' + file, 'at286% ');
  }
  await command('echo rejected | /tmp/fdappend /tmp/missing-dir/notes', 'at286% ');
  await command('echo $?', '\r\n1\r\n');
  await command('echo rejected | /tmp/fdappend /home/guest/intrusion', 'at286% ', games);
  await command('echo $?', '\r\n1\r\n', games);
  await command('echo rejected | /tmp/fdappend /etc/hosts', 'at286% ');
  await command('echo $?', '\r\n1\r\n');
  await command('rm /tmp/fddir/notes', 'at286% ');
  await command('rmdir /tmp/fddir', 'at286% ');

  await command('write life.c int main(void){ char b[16]; int n;', 'at286% ');
  await command('append life.c int w=open("/tmp/fd-life", O_RDWR|O_CREAT|O_TRUNC,0666),r=open("/tmp/fd-life",O_RDONLY);', 'at286% ');
  await command('append life.c if(w<0 || r<0 || write(w,"first",5)!=5) return 1; sleep(3);', 'at286% ');
  await command('append life.c if(ftruncate(w,4) || lseek(w,4,SEEK_SET)!=4) return 2;', 'at286% ');
  await command('append life.c if(write(w,"tsecond",7)!=7 || lseek(r,-11,SEEK_END)!=0) return 3;', 'at286% ');
  await command('append life.c n=read(r,b,16);', 'at286% ');
  await command('append life.c write(1,b,n); close(r); close(w); return n; }', 'at286% ');
  await command('cc life.c', 'bytes of 80286 code');
  const renamedJob = await startJob(command, './a.out &');
  await command('jobs', renamedJob + ' ttyp0 S    ./a.out');
  await command('write /tmp/fd-renamed old destination', 'at286% ', games);
  await command('mv /tmp/fd-life /tmp/fd-renamed', 'at286% ', games);
  await command('fg ' + renamedJob, '\r\nfirstsecond', guest, 6500);
  await command('echo $?', '\r\n11\r\n');
  await command('cat /tmp/fd-renamed', '\r\nfirstsecond', games);
  await command('cat /tmp/fd-life', 'No such file');
  await command('write reuse.sh rm /tmp/fd-life', 'at286% ', games);
  await command('append reuse.sh write /tmp/fd-life replacement', 'at286% ', games);
  const unlinkedJob = await startJob(command, './a.out &');
  await command('jobs', unlinkedJob + ' ttyp0 S    ./a.out');
  await command('sh reuse.sh', 'at286% ', games);
  await command('fg ' + unlinkedJob, '\r\nfirstsecond', guest, 6500);
  await command('echo $?', '\r\n11\r\n');
  await command('cat /tmp/fd-life', '\r\nreplacement\r\n', games);
  await command('rm reuse.sh', 'at286% ', games);

  await command('write fdgap.c int main(void){ char b[8]; int a=open("/tmp/fd-life", O_RDWR|O_TRUNC);', 'at286% ');
  await command('append fdgap.c write(a,"ABC",3); int r=open("/tmp/fd-life", O_RDWR|O_TRUNC);', 'at286% ');
  await command('append fdgap.c if(open("/tmp/fd-life",O_WRONLY|O_CREAT|O_EXCL,0666)!=-1) return 1;', 'at286% ');
  await command('append fdgap.c write(a,"Z",1); int n=read(r,b,8);', 'at286% ');
  await command('append fdgap.c if(n!=4 || b[0]!=0 || b[1]!=0 || b[2]!=0 || b[3]!=\'Z\') return 2; return 0; }', 'at286% ');
  await command('cc fdgap.c', 'bytes of 80286 code');
  await command('./a.out', 'at286% ');
  await command('echo $?', '\r\n0\r\n');
  await command('write redir.c int main(void){int d=open("/tmp/fd-life", O_WRONLY|O_TRUNC);', 'at286% ');
  await command('append redir.c if(d<0 || write(d,"new",3)!=3) return 1; puts("redirected"); return 0; }', 'at286% ');
  await command('cc redir.c', 'bytes of 80286 code');
  await command('./a.out > /tmp/fd-redirect', 'at286% ');
  await command('echo $?', '\r\n0\r\n');
  await command('cat /tmp/fd-life', '\r\nnew');
  await command('cat /tmp/fd-redirect', '\r\nredirected\r\n');
  for (const file of ['life.c', 'fdgap.c', 'redir.c', '/tmp/fd-life', '/tmp/fd-renamed', '/tmp/fdappend', '/tmp/fd-redirect']) {
    await command('rm ' + file, 'at286% ');
  }
  console.log('Passed: native create, append, truncate, rename, and shared open files surviving unlink and reuse.');
}
