export interface CommandEntry {
  cmd: string;
  label: string;
  group: 'drive' | 'light';
  detail: string;
}

export const COMMAND_LIST: CommandEntry[] = [
  { cmd: 'U', label: 'Forward', group: 'drive', detail: 'D5=255, D7=255' },
  { cmd: 'D', label: 'Backward', group: 'drive', detail: 'D6=255, D8=255' },
  { cmd: 'L', label: 'Left Pivot', group: 'drive', detail: 'D7=255' },
  { cmd: 'R', label: 'Right Pivot', group: 'drive', detail: 'D5=255' },
  { cmd: 'S', label: 'Stop', group: 'drive', detail: 'D5–D8=0' },
  { cmd: 'T', label: 'Forward + Left', group: 'drive', detail: 'D5=128, D7=255' },
  { cmd: 'F', label: 'Forward (Up) + Right', group: 'drive', detail: 'D5=255, D7=128' },
  { cmd: 'H', label: 'Backward (Down) + Left', group: 'drive', detail: 'D6=128, D8=255' },
  { cmd: 'G', label: 'Backward (Down) + Right', group: 'drive', detail: 'D6=255, D8=128' },
  { cmd: '1', label: 'Headlight ON', group: 'light', detail: 'D2 (GPIO4) HIGH' },
  { cmd: '2', label: 'Headlight OFF', group: 'light', detail: 'D2 (GPIO4) LOW' },
  { cmd: '3', label: 'Backlight ON', group: 'light', detail: 'D3 (GPIO0) HIGH' },
  { cmd: '4', label: 'Backlight OFF', group: 'light', detail: 'D3 (GPIO0) LOW' },
];
