import { FirmwareView } from './components/FirmwareView';

export default function App() {
  return (
    <div className="min-h-screen bg-[#F5F6F8] text-[#111827]">
      <header className="border-b border-[#E2E6EC] bg-white">
        <div className="mx-auto flex max-w-[1040px] items-center justify-between gap-4 px-5 py-4">
          <span className="text-lg font-bold tracking-tight text-[#0F172A] whitespace-nowrap shrink-0">
            RC Car Firmware
          </span>
          <span className="text-xs text-[#64748B] whitespace-nowrap">
            NodeMCU ESP8266 · Arduino UNO
          </span>
        </div>
      </header>

      <main className="mx-auto max-w-[1040px] px-5 py-8">
        <div className="mb-6">
          <h1 className="text-2xl font-bold tracking-tight text-[#0F172A] text-balance">
            Updated Arduino IDE Sketches
          </h1>
          <p className="mt-1.5 text-sm text-[#475569]">
            bridge.py and the car horn are removed. Copy or download these updated sketches directly into the Arduino IDE to pair the car with your own Bluetooth app and run the joystick standalone.
          </p>
        </div>

        <FirmwareView />
      </main>
    </div>
  );
}
