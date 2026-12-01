// Netplay's Mario Party 2 side: where the game keeps what lib/mario-party-engine's netplay reads and writes (its
// GameSpec, src/netplay/netplay.h there), which src/main/main.cpp starts it with. The hooks the engine's netplay needs
// in the game are us.toml's (the netplay section there lists them). Everything here is by the decomp's symbols (syms/,
// lib/marioparty2), and mostly where Mario Party 1 keeps the same (its src/netplay/mario_party.cpp), the engine being
// the same code.
//
// The environment: the engine's src/netplay/core/netplay_core.cpp lists netplay's variables.

#include "../../lib/mario-party-engine/src/netplay/netplay.h"

#include <string>

#ifndef MP_BUILD_COMMIT
#define MP_BUILD_COMMIT ""
#endif

namespace {
    mp_netplay::GameSpec spec() {
        mp_netplay::GameSpec s;
        s.game_id = "marioparty2";
        s.save_file_name = "marioparty2.n64.us.1.0.bin";
        s.rom_hash = 0xd2dbfb3b4d7a5e81ULL; // src/main/main.cpp's supported_games
        s.save_size = 0x200;                // 4 Kbit of EEPROM

        // The pad ring: func_80016A44_17644 fills it at each VI, func_80016F54_17B54 drains it once a frame through
        // func_80016BD0_177D0.
        s.ring = 0x800D8040;       // 8 entries of 4 OSContPads
        s.ring_count = 0x800D8180; // entries waiting
        s.ring_read = 0x800D8182;  // the last entry read; the next to write after it
        s.vi_count = 0x800FDC6C;     // the VIs since boot (the VI handler's count)
        s.frames_drawn = 0x800FD848; // the frames drawn since boot

        // What the hash leaves out: RDRAM the runtime and the game's system threads write as real time passes, which
        // two runs of the same inputs never share and the game's logic never reads back. Found by diffing RDRAM
        // between a recording and its replay (Mario Party 1's tools/netplay_rdram_diff.py).
        s.excluded = {
            { 0x800CB0A0, 0x800CB0A4 }, // the main loop's count of frames queued to draw
            { 0x800D53F0, 0x800D5750 }, // the boot's two OSThreads, which hold the runtime's own pointers
            { 0x800D58F0, 0x800D7F98 }, // the sound driver's thread: its stack, OSThread (0x800D7920), queues, ring
            // The swap chain's stack, which grows down from 0x800DB5C0 (the game hands osCreateThread the start of
            // the array it means for it), its task, queues and messages
            { 0x800DB1C0, 0x800DEF58 },
            // A board's background loader's threads 0x65 and 0x64 (below): their OSThreads, which hold the runtime's
            // own pointers, and their stacks, where the one that has handed its piece on may still be going
            { 0x800DFF48, 0x800E12C0 },
            { 0x800E2150, 0x800E2850 }, // the performance meter's times (osGetTime), queue and display list
            { 0x800EB918, 0x800ED600 }, // the VI's queue, threads and stacks, the scheduler's queues, the SI manager's
            // D_800ED660: SprDispCheck's four corners of the sprite it last drew, as the window's width places them
            // (lib/mario-party-engine's src/hud.cpp), which only it reads
            { 0x800ED660, 0x800ED680 },
            { 0x800ED860, 0x800ED890 }, // the Rumble Paks' state, which the SI manager's thread counts down at each VI
                                        // and only the motors read
            { 0x800F8418, 0x800F841C }, // currFrameBuffer
            { 0x800F8C44, 0x800F8C48 }, // frames the swap chain has shown
            { 0x800F8F30, 0x800F8F78 }, // the swap chain's task data and queues
            { 0x800F9058, 0x800F9208 }, // the swap chain's thread
            { 0x800F9298, 0x800F92B0 }, // a message queue
            { 0x800FA724, 0x800FC730 }, // a thread's stack
            { 0x800FD3C8, 0x800FD3E0 }, // the SI manager's queue
            { 0x800FD848, 0x800FD84C }, // a count of frames shown
            // D_800FDBCC: where the frame's display list has got to, which reaches further in a window wider than 4:3
            // (lib/mario-party-engine's camera_view.c adds RT64's commands there) and is only drawn
            { 0x800FDBCC, 0x800FDBD0 },
            { 0x800FDC68, 0x800FDC70 }, // nextFrameBuffer, the VI count
            // The audio heap (0x80000 bytes, which the game hands the sound driver as it starts), which the sound
            // driver's thread writes as it makes the sound, by where in its buffers its own registers have it. A copy
            // that takes a save up from its boot (joining a party again) has its thread elsewhere in them; a take-up
            // takes the heap from the save all the same (audio_heap, below).
            { 0x802E0000, 0x80360000 },
        };
        // Left out of the hash but not kept through a resync: a flag of the sound driver's, and the graphics'
        // messages' ring (0x40 of 0x14 bytes). Two copies' differ once they have gone back to a save, by what each had
        // in flight.
        s.unhashed = {
            { 0x800F8428, 0x800F842C },
            { 0x800F8720, 0x800F8C20 },
        };
        s.audio_heap = 0x802E0000;        // the audio heap, above
        s.sound_thread_area = 0x800D58F0; // the sound driver's thread's stack, OSThread and queues
        s.sound_thread = 0x800D7920;      // its OSThread, which stays this copy's

        // The game's heaps: perm_heap_addr's and temp_heap_addr's.
        s.heaps = { 0x800DEFD0, 0x800DEFE0 };
        s.process_top = 0x800EB8EC; // processtop
        // The processes the game keeps for good, each a loop that sleeps a frame at a time: three from boot, and the
        // message windows' (func_8008B6F4_8C2F4), which func_80088640_89240 starts as the first scene sets up and which
        // goes back to its sleep with nothing kept in its registers.
        s.kept_processes = { 0x8001C81C, 0x8001C868, 0x8001C894, 0x8008B6F4 };

        // The display lists the logic writes each frame: their count, the commands in each, and their addresses.
        s.dl_count = 0x800FDBCA;
        s.dl_size = 0x8010116E;
        s.dl_list = 0x800FD810;

        // The frames handed to the swap chain's thread (func_8001CCDC_1D8DC) and not yet drawn, which a take-up waits
        // to come to 0.
        s.gfx_in_flight = 0x800F8F60;
        s.overlay_now = 0x800FA63C; // the overlay omOvlGotoEx last went to

        // GW_PLAYER: 0x34 bytes each, the port at +3, flags a half at +6 (bit 0: a computer)
        s.players = 0x800FD2C0;
        s.player_size = 0x34;

        // The sound driver's thread (func_800161D4_16DD4), its retraces from the VI handler (func_8007E5DC_7F1DC's
        // clients) on its queue; the scheduler's queue of sound tasks (func_8007E754_7F354's); and the driver's count
        // of retraces. func_80016320_16F20 makes 544 (D_800D7BB6) less what is queued, plus 80 (D_800D7BBA), to 16,
        // plus 16, and no fewer than 528 (D_800D7BAC): the lengths it is answered make 544, 528, 528 samples in turn,
        // 533 1/3 a retrace on average.
        s.audio_queue = 0x800D7AD0;
        s.client_list = 0x800EB910;
        s.task_queue = 0x800F8F40;
        s.task_slot = 0x3C;
        s.audio_retraces = 0x800D7B98;
        s.ai_lengths[0] = 96 * 4;
        s.ai_lengths[1] = 112 * 4;
        s.ai_lengths[2] = 112 * 4;

        // A board's background loader (func_800513FC_51FFC starts it): func_800518B8_524B8 sends a piece to thread
        // 0x65, which reads it from the ROM, and 0x64 decompresses it, at the priority func_80051510_52110 gives it
        // (us.toml's hooks wait for each piece).
        s.threads = {
            { 0x800E0900, 0x64, 0x800512F8, 0x800E12C0, 0x800E12C0, 1, 0x800E0AB0 },
            { 0x800DFF48, 0x65, 0x80051054, 0x800E0900, 0x800DFE68, 4 },
        };
        return s;
    }
}

// src/main/main.cpp, as the program starts.
void mario_party_2_netplay_init(const ultramodern::input::callbacks_t& callbacks, const std::string& version) {
    mp_netplay::init(spec(), callbacks, version, MP_BUILD_COMMIT);
}
