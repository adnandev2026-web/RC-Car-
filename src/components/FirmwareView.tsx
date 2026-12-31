import { useState } from 'react';
import { Check, Copy, Download } from 'lucide-react';
import carFirmware from '../../car_receiver/car_receiver.ino?raw';
import joystickFirmware from '../../joystick_controller/joystick_controller.ino?raw';
import { COMMAND_LIST } from '../lib/protocol';

type SketchKey = 'car' | 'joystick';

const SKETCHES: Record<
  SketchKey,
  { title: string; filename: string; board: string; code: string }
> = {
  car: {
    title: 'Car Receiver',
    filename: 'car_receiver.ino',
    board: 'NodeMCU ESP8266 (ESP-12E)',
    code: carFirmware,
  },
  joystick: {
    title: 'Joystick Hub',
    filename: 'joystick_controller.ino',
    board: 'Arduino UNO',
    code: joystickFirmware,
  },
};

export function FirmwareView() {
  const [selected, setSelected] = useState<SketchKey>('car');
  const [copied, setCopied] = useState(false);

  const active = SKETCHES[selected];

  const handleCopy = async () => {
    try {
      await navigator.clipboard.writeText(active.code);
      setCopied(true);
      window.setTimeout(() => setCopied(false), 1800);
    } catch {
      setCopied(false);
    }
  };

  const handleDownload = () => {
    const blob = new Blob([active.code], { type: 'text/plain;charset=utf-8' });
    const url = URL.createObjectURL(blob);
    const link = document.createElement('a');
    link.href = url;
    link.download = active.filename;
    document.body.appendChild(link);
    link.click();
    link.remove();
    URL.revokeObjectURL(url);
  };

  return (
    <div className="space-y-6">
      {/* Command Reference Table */}
      <section className="rounded-xl border border-[#DCE1E8] bg-white p-5">
        <div className="mb-4 flex flex-wrap items-baseline justify-between gap-2">
          <h2 className="text-base font-semibold text-[#111827]">
            Car Command Map
          </h2>
          <span className="text-xs text-[#64748B]">
            Single-character · 9600 baud · Case-insensitive · No horn
          </span>
        </div>

        <div className="overflow-x-auto">
          <table className="w-full min-w-[520px] border-collapse text-left text-sm">
            <thead>
              <tr className="border-b border-[#E2E8F0] text-xs font-medium text-[#64748B]">
                <th className="py-2 pr-4">Command</th>
                <th className="py-2 pr-4">Action</th>
                <th className="py-2 pr-4">Category</th>
                <th className="py-2">Hardware Output</th>
              </tr>
            </thead>
            <tbody>
              {COMMAND_LIST.map((entry) => (
                <tr key={entry.cmd} className="border-b border-[#F1F5F9] last:border-b-0">
                  <td className="py-2 pr-4 font-mono font-semibold text-[#0284C7]">
                    {entry.cmd}
                  </td>
                  <td className="py-2 pr-4 text-[#0F172A]">{entry.label}</td>
                  <td className="py-2 pr-4 text-xs text-[#64748B] capitalize">
                    {entry.group}
                  </td>
                  <td className="py-2 font-mono text-xs text-[#475569] tabular-nums">
                    {entry.detail}
                  </td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      </section>

      {/* Firmware Code Viewer */}
      <section className="overflow-hidden rounded-xl border border-[#DCE1E8] bg-white">
        <div className="flex flex-wrap items-center justify-between gap-3 border-b border-[#E8ECF1] px-5 py-3.5">
          <div className="flex items-center gap-4">
            <div className="flex items-center gap-1 rounded-lg bg-[#F1F5F9] p-1">
              <button
                type="button"
                onClick={() => setSelected('car')}
                className={`rounded-md px-3 py-1.5 text-xs font-medium transition-colors whitespace-nowrap ${
                  selected === 'car'
                    ? 'bg-white text-[#0F172A] shadow-sm'
                    : 'text-[#64748B] hover:text-[#0F172A]'
                }`}
              >
                car_receiver.ino
              </button>
              <button
                type="button"
                onClick={() => setSelected('joystick')}
                className={`rounded-md px-3 py-1.5 text-xs font-medium transition-colors whitespace-nowrap ${
                  selected === 'joystick'
                    ? 'bg-white text-[#0F172A] shadow-sm'
                    : 'text-[#64748B] hover:text-[#0F172A]'
                }`}
              >
                joystick_controller.ino
              </button>
            </div>
            <span className="hidden text-xs text-[#64748B] sm:inline">
              {active.board}
            </span>
          </div>

          <div className="flex items-center gap-2">
            <button
              type="button"
              onClick={handleCopy}
              className="inline-flex items-center gap-1.5 rounded-lg border border-[#DCE1E8] bg-white px-3 py-1.5 text-xs font-medium text-[#334155] transition-colors hover:bg-[#F8FAFC] whitespace-nowrap shrink-0"
            >
              {copied ? <Check className="h-3.5 w-3.5 text-[#059669]" /> : <Copy className="h-3.5 w-3.5" />}
              {copied ? 'Copied' : 'Copy Code'}
            </button>
            <button
              type="button"
              onClick={handleDownload}
              className="inline-flex items-center gap-1.5 rounded-lg bg-[#0F172A] px-3 py-1.5 text-xs font-medium text-white transition-colors hover:bg-[#1E293B] whitespace-nowrap shrink-0"
            >
              <Download className="h-3.5 w-3.5" />
              Download .ino
            </button>
          </div>
        </div>

        <pre className="max-h-[540px] overflow-auto bg-[#0F172A] p-5 font-mono text-xs leading-relaxed text-[#E2E8F0]">
          <code>{active.code}</code>
        </pre>
      </section>
    </div>
  );
}
