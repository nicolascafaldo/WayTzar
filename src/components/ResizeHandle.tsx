import React, { useRef, useState } from 'react';

interface ResizeHandleProps {
  direction: 'vertical' | 'horizontal';
  onDragDelta: (deltaPx: number) => void;
  onDoubleClick?: () => void;
  label: string;
}

export const ResizeHandle: React.FC<ResizeHandleProps> = ({
  direction,
  onDragDelta,
  onDoubleClick,
  label,
}) => {
  const [dragging, setDragging] = useState(false);
  const lastPosRef = useRef(0);

  const handlePointerDown = (e: React.PointerEvent) => {
    e.preventDefault();
    e.stopPropagation();
    setDragging(true);
    lastPosRef.current = direction === 'vertical' ? e.clientX : e.clientY;
    document.body.style.cursor = direction === 'vertical' ? 'col-resize' : 'row-resize';
    document.body.style.userSelect = 'none';

    const onMove = (ev: PointerEvent) => {
      const current = direction === 'vertical' ? ev.clientX : ev.clientY;
      const delta = current - lastPosRef.current;
      lastPosRef.current = current;
      if (delta !== 0) onDragDelta(delta);
    };

    const onUp = () => {
      setDragging(false);
      document.body.style.cursor = '';
      document.body.style.userSelect = '';
      window.removeEventListener('pointermove', onMove);
      window.removeEventListener('pointerup', onUp);
    };

    window.addEventListener('pointermove', onMove);
    window.addEventListener('pointerup', onUp);
  };

  const isVertical = direction === 'vertical';

  return (
    <div
      role="separator"
      aria-orientation={isVertical ? 'vertical' : 'horizontal'}
      aria-label={label}
      title={`${label} (drag to resize${onDoubleClick ? ', double-click to reset' : ''})`}
      onPointerDown={handlePointerDown}
      onDoubleClick={onDoubleClick}
      className={`group relative shrink-0 z-20 transition-colors ${
        isVertical
          ? 'w-[5px] -mx-[2px] cursor-col-resize'
          : 'h-[5px] -my-[2px] cursor-row-resize'
      }`}
    >
      <div
        className={`absolute transition-colors ${
          isVertical ? 'inset-y-0 left-[2px] w-[1px]' : 'inset-x-0 top-[2px] h-[1px]'
        }`}
        style={{
          backgroundColor: dragging ? 'var(--k-accent)' : 'var(--k-border)',
        }}
      />
      <div
        className={`absolute opacity-0 group-hover:opacity-100 transition-opacity ${
          isVertical ? 'inset-y-0 left-[1px] w-[3px]' : 'inset-x-0 top-[1px] h-[3px]'
        }`}
        style={{
          backgroundColor: 'var(--k-accent)',
          opacity: dragging ? 1 : undefined,
        }}
      />
    </div>
  );
};
