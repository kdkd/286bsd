import { spawnSync } from 'node:child_process';
import { copyFileSync, existsSync, mkdtempSync, readFileSync, realpathSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { basename, dirname, isAbsolute, join, relative, resolve, sep } from 'node:path';

const compilerDir = 'DEVEL/I16GNU/BIN';
const gccRuntimeDir = 'DEVEL/I16GNU/LIB/GCC/IA16-ELF/6';
const executables = new Map([['gcc', 'I16GCC.EXE'], ['ld', 'I16LD.EXE']]);
const begin = 'BSD286_DOS_TOOL_BEGIN';
const success = 'BSD286_DOS_TOOL_OK';
const failure = 'BSD286_DOS_TOOL_FAILED';

function dosPath(path, project) {
  if (!isAbsolute(path)) return path;
  const relativePath = relative(project, path);
  if (relativePath === '..' || relativePath.startsWith('..' + sep) || isAbsolute(relativePath)) {
    throw new Error(`File is outside the mounted project: ${path}`);
  }
  return 'P:/' + relativePath.split(sep).join('/');
}

function responseArgument(arg, project) {
  if (/[\r\n\0]/.test(arg)) throw new Error('Invalid newline or NUL in a tool argument');
  const prefix = arg.match(/^(-[ILT])(?=\/)/)?.[1] ?? '';
  const path = prefix ? arg.slice(prefix.length) : arg;
  const value = prefix + dosPath(path, project);
  return '"' + value.replace(/["\\]/g, '\\$&') + '"';
}

function mount(drive, path) {
  if (/["\r\n]/.test(path)) throw new Error(`Cannot mount DOS path ${path}`);
  return `mount ${drive} "${path}"`;
}

function mountLayoutIncludes(args, project) {
  const mounts = new Map();
  const drives = 'EFGHIJKLMNOQRSTUVWXYZ';

  function includePath(path) {
    if (/^[a-z]:/i.test(path)) return path;
    const include = resolve(project, path);
    const layout = dirname(include);
    if (basename(include) !== 'include' || relative(project, layout).split(sep)[0] === '..' ||
        !existsSync(join(layout, '286bsd.ld')) || !existsSync(join(include, 'sys', 'syslimits.h'))) return path;
    if (!mounts.has(layout) && mounts.size < drives.length) {
      mounts.set(layout, drives[mounts.size]);
    }
    const drive = mounts.get(layout);
    return drive ? drive + ':/include' : path;
  }

  const options = args.map((arg, index) => {
    if (args[index - 1] === '-I') return includePath(arg);
    if (arg.startsWith('-I') && arg.length > 2) return '-I' + includePath(arg.slice(2));
    return arg;
  });
  return { options, mounts: [...mounts].map(([path, drive]) => mount(drive, path)) };
}

function run(name, args) {
  const executable = executables.get(name);
  if (!executable || args.length === 0) throw new Error('Usage: node tools/ia16-dosbox.mjs gcc|ld ARG ...');
  const root = process.env.BSD286_IA16_DOS_ROOT;
  if (!root) throw new Error('Set BSD286_IA16_DOS_ROOT to the DOS compiler drive');
  const compilerDrive = realpathSync(root);
  if (!existsSync(join(compilerDrive, compilerDir, executable))) {
    throw new Error(`Missing ${executable} under ${compilerDir} on the DOS compiler drive`);
  }

  const project = realpathSync(process.cwd());
  // DJGPP can lose nested long paths while probing the generated ABI headers.
  // Mount the generated layout separately and keep other include paths intact.
  const include = name === 'gcc' ? mountLayoutIncludes(args, project) : { options: args, mounts: [] };
  args = include.options;
  const work = mkdtempSync(join(tmpdir(), '286-ia16-dosbox-'));
  try {
    const serial = join(work, 'serial.log');
    const headers = join(compilerDrive, gccRuntimeDir, 'INCLUDE');
    const shortHeader = join(headers, 'STDINT-G.H');
    if (name === 'gcc' && existsSync(shortHeader) && !existsSync(join(headers, 'stdint-gcc.h'))) {
      copyFileSync(shortHeader, join(work, 'stdint-gcc.h'));
      args = ['-isystem', 'D:/', ...args];
    }
    const protectedRuntime = gccRuntimeDir + '/PMODE/FREESTAN';
    const protectedQuery = ['-print-libgcc-file-name', '-mprotected-mode', '-ffreestanding', '-mcdecl']
      .every(option => args.includes(option)) &&
      ['-mcmodel=tiny', '-mcmodel=small'].some(option => args.includes(option));
    if (name === 'gcc' && protectedQuery && !args.some(arg => arg.startsWith('-B')) &&
        existsSync(join(compilerDrive, protectedRuntime, 'LIBGCC.A'))) {
      // The DOS distribution truncates "freestanding" to an 8.3 name.
      args = ['-B', 'C:/' + protectedRuntime + '/', ...args];
    }
    writeFileSync(join(work, 'ARGS.RSP'), args.map(arg => responseArgument(arg, project)).join('\r\n') + '\r\n');
    writeFileSync(join(work, 'DJGPP.ENV'), '+TMPDIR=d:/\r\n');
    const batch = [
      '@echo off', 'ctty com1', `set PATH=C:\\${compilerDir.replaceAll('/', '\\')}`,
      'set DJDIR=C:/DEVEL/I16GNU', 'set DJGPP=D:/DJGPP.ENV', 'set TEMP=D:/', 'set TMP=D:/', 'p:',
      `echo ${begin}`, `${executable} @D:/ARGS.RSP`, 'if errorlevel 1 goto failed',
      `echo ${success}`, 'exit', ':failed', `echo ${failure}`, 'exit', '',
    ];
    writeFileSync(join(work, 'RUN.BAT'), batch.join('\r\n'));
    const command = [
      '-defaultconf', '-nogui', '-nomenu', '-fastlaunch', '-set', 'lfn=true',
      '-set', 'cputype=486', '-set', 'core=normal', '-set', 'memsize=64',
      '-set', `serial1=file file:${serial}`, '-c', mount('c', compilerDrive), '-c', mount('p', project),
      '-c', mount('d', work), ...include.mounts.flatMap(command => ['-c', command]),
      '-c', 'd:', '-c', 'run.bat', '-time-limit', '180',
    ];
    const options = {
      cwd: work, encoding: 'utf8', timeout: 185000, maxBuffer: 2 * 1024 * 1024,
      env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' },
    };
    const dosbox = process.env.DOSBOX || 'dosbox-x';
    let result, transcript;
    for (let attempt = 0; attempt < 2; ++attempt) {
      if (attempt) {
        process.stderr.write('ia16-dosbox: retrying after an empty DOSBox-X startup log\n');
        rmSync(serial, { force: true });
      }
      result = spawnSync(dosbox, command, options);
      if (result.error) throw result.error;
      transcript = existsSync(serial) ? readFileSync(serial, 'latin1') : '';
      // A started compiler can have side effects. Retry only a silent exit.
      if (transcript.trim() || result.signal === 'SIGINT' || result.signal === 'SIGTERM') break;
    }
    const log = transcript.split(/\r\n|\r|\n/);
    const start = log.indexOf(begin);
    const end = log.findIndex((line, index) => index > start && (line === success || line === failure));
    if (start < 0 || end < 0) {
      const details = transcript.trim() || result.stderr || result.stdout || '';
      const status = result.signal ?? `exit ${result.status}`;
      throw new Error(`DOS tool did not report a result (${status})\n${details.slice(-2000)}`);
    }
    const output = log.slice(start + 1, end).join('\n');
    if (log[end] === failure) {
      process.stderr.write((output || `${executable} returned an error in DOSBox-X`) + '\n');
      process.exitCode = 1;
    } else if (output) {
      process.stdout.write(output + '\n');
    }
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
}

try {
  const [name, ...args] = process.argv.slice(2);
  run(name, args);
} catch (error) {
  console.error('ia16-dosbox: ' + error.message);
  process.exitCode = 1;
}
