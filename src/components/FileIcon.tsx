import React from 'react';
import {
  Archive,
  Disc,
  File,
  FileCode2,
  FileImage,
  FileText,
  Film,
  Folder,
  Link2,
  Music,
  Terminal,
} from 'lucide-react';
import { VfsNode } from '../types/waytzar';

interface FileIconProps {
  node: VfsNode;
  size?: number;
}

export const FileIcon: React.FC<FileIconProps> = ({ node, size = 18 }) => {
  const isHidden = node.name.startsWith('.');
  const opacityClass = isHidden ? 'opacity-65' : '';

  const renderBase = () => {
    if (node.kind === 'directory' || (node.kind === 'symlink' && node.mimeType === 'inode/directory')) {
      return (
        <Folder
          size={size}
          className={`shrink-0 ${opacityClass}`}
          style={{ color: 'var(--k-folder)', fill: 'var(--k-folder)', fillOpacity: 0.2 }}
        />
      );
    }

    switch (node.mimeType) {
      case 'text/x-c++src':
        return <FileCode2 size={size} className={`shrink-0 ${opacityClass}`} style={{ color: 'var(--k-accent)' }} />;
      case 'application/x-shellscript':
        return <Terminal size={size} className={`shrink-0 ${opacityClass}`} style={{ color: 'var(--k-success)' }} />;
      case 'text/markdown':
      case 'text/plain':
      case 'application/pdf':
        return (
          <FileText
            size={size}
            className={`shrink-0 ${opacityClass}`}
            style={{ color: node.mimeType === 'application/pdf' ? 'var(--k-danger)' : 'var(--k-text-secondary)' }}
          />
        );
      case 'image/svg+xml':
      case 'image/png':
      case 'image/jpeg':
        return <FileImage size={size} className={`shrink-0 ${opacityClass}`} style={{ color: '#c084fc' }} />;
      case 'audio/flac':
        return <Music size={size} className={`shrink-0 ${opacityClass}`} style={{ color: '#f472b6' }} />;
      case 'video/mp4':
        return <Film size={size} className={`shrink-0 ${opacityClass}`} style={{ color: '#fb923c' }} />;
      case 'application/x-archive':
        return <Archive size={size} className={`shrink-0 ${opacityClass}`} style={{ color: 'var(--k-warning)' }} />;
      case 'application/x-iso9660-image':
        return <Disc size={size} className={`shrink-0 ${opacityClass}`} style={{ color: 'var(--k-accent)' }} />;
      default:
        return <File size={size} className={`shrink-0 ${opacityClass}`} style={{ color: 'var(--k-text-muted)' }} />;
    }
  };

  if (node.kind === 'symlink') {
    return (
      <span className="relative inline-flex items-center justify-center shrink-0">
        {renderBase()}
        <Link2
          size={Math.max(10, Math.round(size * 0.55))}
          className="absolute -bottom-0.5 -right-1 rounded-sm"
          style={{ color: 'var(--k-accent)', backgroundColor: 'var(--k-surface)' }}
        />
      </span>
    );
  }

  return renderBase();
};
