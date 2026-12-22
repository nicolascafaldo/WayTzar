import React, { useEffect, useRef, useState } from 'react';
import { Terminal as TerminalIcon, X } from 'lucide-react';
import { VfsNode } from '../types/waytzar';
import {
  formatBytes,
  formatPosixMode,
  HOME_PATH,
  joinPath,
  normalizePath,
} from '../utils/vfsOps';

interface TerminalLine {
  id: string;
  kind: 'prompt' | 'output' | 'error';
  text: string;
}

interface TerminalDrawerProps {
  height: number;
  cwd: string;
  vfs: Record<string, VfsNode>;
  onNavigate: (path: string) => void;
  onCreateDir: (fullPath: string) => void;
  onCreateFile: (fullPath: string) => void;
  onDeletePath: (fullPath: string) => void;
  onChmod: (fullPath: string, mode: number) => void;
  onClose: () => void;
}

export const TerminalDrawer: React.FC<TerminalDrawerProps> = ({
  height,
  cwd,
  vfs,
  onNavigate,
  onCreateDir,
  onCreateFile,
  onDeletePath,
  onChmod,
  onClose,
}) => {
  const [lines, setLines] = useState<TerminalLine[]>([
    {
      id: 'welcome',
      kind: 'output',
      text: 'Waytzar embedded PTY (synced to active pane). Type "help" for available commands.',
    },
  ]);
  const [input, setInput] = useState('');
  const [history, setHistory] = useState<string[]>([]);
  const [histIdx, setHistIdx] = useState(-1);
  const endRef = useRef<HTMLDivElement>(null);
  const inputRef = useRef<HTMLInputElement>(null);

  useEffect(() => {
    endRef.current?.scrollIntoView({ behavior: 'smooth' });
  }, [lines]);

  const shortCwd = cwd.startsWith(HOME_PATH) ? '~' + cwd.slice(HOME_PATH.length) : cwd;

  const resolveArg = (arg: string) => {
    if (arg.startsWith('/') || arg.startsWith('~')) return normalizePath(arg);
    return normalizePath(joinPath(cwd, arg));
  };

  const runCommand = (raw: string) => {
    const cmdLine = raw.trim();
    const promptLine: TerminalLine = {
      id: `${Date.now()}-p`,
      kind: 'prompt',
      text: `alex@wayland:${shortCwd}$ ${cmdLine}`,
    };
    if (!cmdLine) {
      setLines((prev) => [...prev, promptLine]);
      return;
    }

    setHistory((prev) => [cmdLine, ...prev]);
    setHistIdx(-1);

    const tokens = cmdLine.split(/\s+/);
    const cmd = tokens[0];
    const args = tokens.slice(1);
    const out: TerminalLine[] = [promptLine];
    const pushOut = (text: string, kind: 'output' | 'error' = 'output') => {
      out.push({ id: `${Date.now()}-${Math.random()}`, kind, text });
    };

    switch (cmd) {
      case 'clear':
        setLines([]);
        return;
      case 'help':
        pushOut('Commands: ls [-la], cd <dir>, pwd, mkdir <name>, touch <name>, rm <name>, cat <file>, chmod <octal> <file>, stat <file>, xdg-mime <file>, clear');
        break;
      case 'pwd':
        pushOut(cwd);
        break;
      case 'ls': {
        const showAll = args.some((a) => a.startsWith('-') && a.includes('a'));
        const longFmt = args.some((a) => a.startsWith('-') && a.includes('l'));
        const dirArg = args.find((a) => !a.startsWith('-'));
        const target = dirArg ? resolveArg(dirArg) : cwd;
        const children = Object.values(vfs)
          .filter((n) => n.parentPath === target && (showAll || !n.name.startsWith('.')))
          .sort((a, b) => a.name.localeCompare(b.name));

        if (!vfs[target]) {
          pushOut(`ls: cannot access '${target}': No such file or directory`, 'error');
        } else if (children.length === 0) {
          pushOut('(empty)');
        } else if (longFmt) {
          for (const c of children) {
            pushOut(
              `${formatPosixMode(c.mode, c.kind)}  ${c.owner.padEnd(5)} ${formatBytes(c.size).padStart(9)}  ${c.name}${c.symlinkTarget ? ` -> ${c.symlinkTarget}` : ''}`
            );
          }
        } else {
          pushOut(children.map((c) => (c.kind === 'directory' ? `${c.name}/` : c.name)).join('   '));
        }
        break;
      }
      case 'cd': {
        const dest = args[0] ? resolveArg(args[0]) : HOME_PATH;
        const node = vfs[dest];
        if (!node || node.kind !== 'directory') {
          pushOut(`cd: no such directory: ${args[0] ?? '~'}`, 'error');
        } else {
          onNavigate(dest);
        }
        break;
      }
      case 'mkdir': {
        if (!args[0]) {
          pushOut('mkdir: missing operand', 'error');
        } else {
          const target = resolveArg(args[0]);
          onCreateDir(target);
          pushOut(`created directory '${target}'`);
        }
        break;
      }
      case 'touch': {
        if (!args[0]) {
          pushOut('touch: missing file operand', 'error');
        } else {
          const target = resolveArg(args[0]);
          onCreateFile(target);
          pushOut(`touched '${target}'`);
        }
        break;
      }
      case 'rm': {
        const targetArg = args.find((a) => !a.startsWith('-'));
        if (!targetArg) {
          pushOut('rm: missing operand', 'error');
        } else {
          const target = resolveArg(targetArg);
          if (!vfs[target]) {
            pushOut(`rm: cannot remove '${targetArg}': No such file or directory`, 'error');
          } else {
            onDeletePath(target);
            pushOut(`moved '${target}' to XDG Trash`);
          }
        }
        break;
      }
      case 'cat': {
        if (!args[0]) {
          pushOut('cat: missing file operand', 'error');
        } else {
          const node = vfs[resolveArg(args[0])];
          if (!node || node.kind === 'directory') {
            pushOut(`cat: ${args[0]}: not a readable file`, 'error');
          } else {
            pushOut(node.content ?? '(empty file)');
          }
        }
        break;
      }
      case 'chmod': {
        if (args.length < 2) {
          pushOut('usage: chmod <octal e.g. 755> <file>', 'error');
        } else {
          const parsed = parseInt(args[0], 8);
          const target = resolveArg(args[1]);
          if (Number.isNaN(parsed) || !vfs[target]) {
            pushOut(`chmod: invalid mode or target '${args[1]}'`, 'error');
          } else {
            onChmod(target, parsed & 0o777);
            pushOut(`updated mode of '${args[1]}' to 0${(parsed & 0o777).toString(8).padStart(3, '0')}`);
          }
        }
        break;
      }
      case 'stat': {
        const node = args[0] ? vfs[resolveArg(args[0])] : vfs[cwd];
        if (!node) {
          pushOut(`stat: cannot stat '${args[0]}': No such file`, 'error');
        } else {
          pushOut(`  File: ${node.path}\n  Size: ${node.size} bytes   Mode: ${formatPosixMode(node.mode, node.kind)}   Owner: ${node.owner}:${node.group}\n  MIME: ${node.mimeType}`);
        }
        break;
      }
      case 'xdg-mime': {
        const node = args[0] ? vfs[resolveArg(args[0])] : null;
        if (!node) {
          pushOut('usage: xdg-mime <file>', 'error');
        } else {
          pushOut(node.mimeType);
        }
        break;
      }
      default:
        pushOut(`zsh: command not found: ${cmd}. Try "help".`, 'error');
    }

    setLines((prev) => [...prev, ...out]);
  };

  return (
    <section
      aria-label="Embedded Terminal"
      className="shrink-0 flex flex-col"
      style={{
        height: `${height}px`,
        backgroundColor: 'var(--k-window)',
      }}
      onClick={() => inputRef.current?.focus()}
    >
      <div
        className="h-7 px-3 flex items-center justify-between border-b shrink-0 select-none"
        style={{ backgroundColor: 'var(--k-toolbar)', borderColor: 'var(--k-border-subtle)' }}
      >
        <div className="flex items-center gap-2 text-[11.5px] font-medium" style={{ color: 'var(--k-text-secondary)' }}>
          <TerminalIcon size={13} style={{ color: 'var(--k-accent)' }} />
          <span>Terminal</span>
          <span className="font-mono-tabular opacity-65">· {shortCwd}</span>
        </div>
        <button
          type="button"
          title="Close Terminal (F4)"
          onClick={onClose}
          className="p-0.5 cursor-pointer"
          style={{ color: 'var(--k-text-muted)' }}
        >
          <X size={13} />
        </button>
      </div>

      <div className="flex-1 overflow-y-auto k-scroll px-3 py-2 font-mono-tabular text-[12px] leading-relaxed space-y-1">
        {lines.map((line) => (
          <pre
            key={line.id}
            className="whitespace-pre-wrap break-all m-0"
            style={{
              color:
                line.kind === 'error'
                  ? 'var(--k-danger)'
                  : line.kind === 'prompt'
                  ? 'var(--k-accent)'
                  : 'var(--k-text-secondary)',
            }}
          >
            {line.text}
          </pre>
        ))}

        <form
          onSubmit={(e) => {
            e.preventDefault();
            runCommand(input);
            setInput('');
          }}
          className="flex items-center gap-2"
        >
          <span className="shrink-0" style={{ color: 'var(--k-success)' }}>
            alex@wayland:{shortCwd}$
          </span>
          <input
            ref={inputRef}
            type="text"
            aria-label="Terminal command input"
            value={input}
            onChange={(e) => setInput(e.target.value)}
            onKeyDown={(e) => {
              if (e.key === 'ArrowUp' && history.length > 0) {
                e.preventDefault();
                const nextIdx = Math.min(histIdx + 1, history.length - 1);
                setHistIdx(nextIdx);
                setInput(history[nextIdx]);
              } else if (e.key === 'ArrowDown') {
                e.preventDefault();
                if (histIdx <= 0) {
                  setHistIdx(-1);
                  setInput('');
                } else {
                  const nextIdx = histIdx - 1;
                  setHistIdx(nextIdx);
                  setInput(history[nextIdx]);
                }
              }
            }}
            className="flex-1 bg-transparent outline-none"
            style={{ color: 'var(--k-text)' }}
          />
        </form>
        <div ref={endRef} />
      </div>
    </section>
  );
};
