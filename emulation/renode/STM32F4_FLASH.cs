// SPDX-License-Identifier: MIT
//
// STM32F405/407 flash interface (RM0090 Rev 22 chapter 3 "Embedded flash memory interface"), the
// parts rto5s uses, for Renode. Compiled at run time by stm32f407.resc (and the boards' .resc):
//   flash_controller: MTD.STM32F4_FLASH @ sysbus 0x40023C00
//       flashBase: 0x08000000
//
//   ACR (0x00)   LATENCY, PRFTEN, ICEN, DCEN read back as written (DCRST/ICRST self-clearing);
//                reset 0
//   KEYR (0x04)  the key sequence 0x45670123, 0xCDEF89AB clears CR.LOCK; a wrong key keeps it locked
//   SR (0x0C)    never busy (BSY stays 0); EOP after an erase; PGSERR when SER/MER/PG/STRT are
//                written while locked; flags are cleared by writing 1
//   CR (0x10)    reset 0x8000'0000 (LOCK); PG, SER, MER, SNB, PSIZE, EOPIE, ERRIE stored; writing
//                STRT = 1 erases with the SER/MER/SNB of the same register value (SER: sector SNB,
//                F407xE sectors 0..7 = 4 x 16, 64, 3 x 128 KB; MER: all) and reads back 0; LOCK is
//                set again by writing 1
//   OPTCR (0x14) reads its reset value 0x0FFF'AAED (no protection, software watchdog)
//
// Why an own model: Renode's STM32F4_FlashController starts an erase from a change callback of
// the whole register. STRT always reads 0, so the reference sequence "CR = SER | SNB; CR |= STRT"
// (RM0090 3.6.3, ST's HAL) does not change the register value and starts nothing; afterwards
// STRT stays latched, and the next change of CR (clearing SER, the next sector number) erases
// with whatever SER/SNB hold then.
// The CPU programs the flash by writing to it; Renode's memory accepts the writes whether PG is
// set or not and does not enforce "program only erased cells" (a model gap).
using System;
using Antmicro.Renode.Core;
using Antmicro.Renode.Logging;
using Antmicro.Renode.Peripherals.Bus;

namespace Antmicro.Renode.Peripherals.MTD
{
    public class STM32F4_FLASH : IDoubleWordPeripheral, IKnownSize
    {
        public STM32F4_FLASH(IMachine machine, ulong flashBase = 0x08000000, int sectors = 8)
        {
            this.machine = machine;
            this.flashBase = flashBase;
            this.sectors = sectors;
            Reset();
        }

        public long Size => 0x400;
        public int Erases { get; private set; }

        public void Reset()
        {
            acr = 0;
            cr = Lock;
            sr = 0;
            keyStep = 0;
        }

        public uint ReadDoubleWord(long offset)
        {
            switch(offset)
            {
                case 0x00: return acr;
                case 0x0C: return sr;
                case 0x10: return cr;
                case 0x14: return 0x0FFFAAED;
                default: return 0;
            }
        }

        public void WriteDoubleWord(long offset, uint value)
        {
            switch(offset)
            {
                case 0x00: acr = value & 0x707; break;  // LATENCY, PRFTEN, ICEN, DCEN; ICRST/DCRST self-clearing
                case 0x04: WriteKey(value); break;
                case 0x0C: sr &= ~(value & (Eop | ErrorFlags)); break;
                case 0x10: WriteControl(value); break;
                default:
                    this.Log(LogLevel.Debug, "write 0x{0:X} to offset 0x{1:X} ignored", value, offset);
                    break;
            }
        }

        private void WriteKey(uint value)
        {
            if(keyStep == 0 && value == Key1)
            {
                keyStep = 1;
            }
            else if(keyStep == 1 && value == Key2)
            {
                cr &= ~Lock;
                keyStep = 0;
            }
            else
            {
                keyStep = 0;
                this.Log(LogLevel.Warning, "wrong flash key 0x{0:X}", value);
            }
        }

        private void WriteControl(uint value)
        {
            if((cr & Lock) != 0)
            {
                if((value & (Pg | Ser | Mer | Strt)) != 0)
                {
                    sr |= PgsErr;
                    this.Log(LogLevel.Warning, "CR written while locked (0x{0:X})", value);
                }
                return;
            }
            cr = (value & StoredBits) | (value & Lock);
            if((value & Strt) == 0)
            {
                return;
            }
            if((value & Mer) != 0)
            {
                for(var s = 0; s < sectors; s++)
                {
                    EraseSector(s);
                }
            }
            else if((value & Ser) != 0)
            {
                var sector = (int)((value >> 3) & 0xF);
                if(sector >= sectors)
                {
                    sr |= PgsErr;
                    this.Log(LogLevel.Warning, "erase of sector {0}: there are {1}", sector, sectors);
                    return;
                }
                EraseSector(sector);
            }
            else
            {
                this.Log(LogLevel.Warning, "STRT without SER or MER (0x{0:X}): ignored", value);
                return;
            }
            sr |= Eop;
        }

        private void EraseSector(int sector)
        {
            var address = flashBase + SectorStart(sector);
            var erased = new byte[SectorBytes(sector)];
            for(var i = 0; i < erased.Length; i++)
            {
                erased[i] = 0xFF;
            }
            machine.SystemBus.WriteBytes(erased, address);
            Erases++;
            this.Log(LogLevel.Debug, "erased sector {0} at 0x{1:X} ({2} KB)", sector, address, erased.Length / 1024);
        }

        // RM0090 Table 5: sectors 0..3 16 KB, 4 64 KB, 5.. 128 KB
        private static ulong SectorStart(int s) => s < 4 ? (ulong)s * 0x4000 : s == 4 ? 0x10000UL : 0x20000UL * (ulong)(s - 4);
        private static int SectorBytes(int s) => s < 4 ? 0x4000 : s == 4 ? 0x10000 : 0x20000;

        private const uint Key1 = 0x45670123, Key2 = 0xCDEF89AB;
        private const uint Pg = 1u << 0, Ser = 1u << 1, Mer = 1u << 2, Strt = 1u << 16, Lock = 1u << 31;
        private const uint StoredBits = Pg | Ser | Mer | (0xFu << 3) | (3u << 8) | (3u << 24);
        private const uint Eop = 1u << 0, PgsErr = 1u << 7, ErrorFlags = (1u << 1) | (0xFu << 4);

        private readonly IMachine machine;
        private readonly ulong flashBase;
        private readonly int sectors;
        private uint acr, cr, sr;
        private int keyStep;
    }
}
