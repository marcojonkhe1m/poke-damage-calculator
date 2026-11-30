/* TODO: (marco) This is not the final platform layer!!!

   - saves
   - asset loading

   - streaky comment
   - got streak
   - too streak this week
   - streaky streak
   - alas, streak again
   - dr streak i presume
   - streak
   - the return of the streaky comment
   - another day, another streak comment
   - gotta streak
   - omdat go niet mee werkt
   - getting streaky with it
   - geen house maar streak
   - today is a day of streak
   - I did code but still need streak
   - first of the month streak
   - made progress
   - state streak
   - streakers
   - streaky steez
   - some streak
   - steak?! no, streak!!
   - started the map command
   - streakway to heaven
   - unmarshal streak
   - other priorities
   - forever streak
   - monday night streak
   - birthday
   - wow streak
   - syrian streak
   - refactored pokedexcli
   - it's streaky
   - streakzorzz
*/
#include "pokecalc.h"

#include <dlfcn.h>
#include <fcntl.h>
#include <ncurses.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>

#include "linux_pokecalc.h"

// TODO: (marco): This is a global for now
global_variable volatile sig_atomic_t GlobalRunning;
global_variable volatile sig_atomic_t GlobalResizeRequested;

global_variable linux_offscreen_buffer GlobalBackbuffer;

static inline uint64_t rdtsc() {
    uint32_t lo, hi;
    __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
};

DEBUG_PLATFORM_FREE_FILE_MEMORY(DEBUGPlatformFreeFileMemory) {
    if (Memory) {
        munmap(Memory, MemorySize);
    }
};

DEBUG_PLATFORM_READ_ENTIRE_FILE(DEBUGPlatformReadEntireFile) {
    debug_read_file_result Result = { };
    int FileDescriptor = open(Filename, O_RDONLY);
    if (FileDescriptor != -1) {
        off64 FileSize;
        FileSize = lseek(FileDescriptor, 0, SEEK_END);
        lseek(FileDescriptor, 0, SEEK_SET);
        if (FileSize != -1 && FileSize != 0) {
            Result.Contents = mmap(
                NULL,
                FileSize,
                PROT_READ | PROT_WRITE,
                MAP_PRIVATE | MAP_ANONYMOUS,
                -1,
                0);
            if (Result.Contents) {
                ssize_t BytesRead = read(FileDescriptor, Result.Contents, FileSize);
                if ((BytesRead != -1) && (FileSize == BytesRead)) {
                    // NOTE:(marco: File read successfully
                    Result.ContentsSize = (int64_t)FileSize;
                }
                else {
                    // TODO:(marco): Logging
                    DEBUGPlatformFreeFileMemory(Result.Contents, FileSize);
                    Result.Contents = 0;
                }
            }
            else {
                // TODO:(marco): Logging
            }
        }
        else {
            // TODO:(marco): Logging
        }
        close(FileDescriptor);
    }
    else {
        // TODO:(marco): Logging
    }
    return Result;
};

DEBUG_PLATFORM_WRITE_ENTIRE_FILE(DEBUGPlatformWriteEntireFile) {
    bool Result = false;
    int FileDescriptor = creat(Filename, S_IRWXU);
    if (FileDescriptor != -1) {
        ssize_t BytesWritten = write(FileDescriptor, Memory, MemorySize);
        if (BytesWritten != -1) {
            // NOTE:(marco: File write successfully
            Result = (BytesWritten == MemorySize);
        }
        else {
            // TODO:(marco): Logging
        }

        close(FileDescriptor);
    }
    else {
        // TODO:(marco): Logging
    }
    return Result;
};

struct linux_app_code {
    void *AppCodeSO;
    // WARNING: (marco) this can be null and should be checked
    app_update_and_render *UpdateAndRender;

    bool IsValid;
};

internal linux_app_code
LinuxLoadAppCode() {
    linux_app_code Result = { };

    Result.AppCodeSO = dlopen("./build/bin/libpokecalc.so", RTLD_NOW);

    if (Result.AppCodeSO) {
        Result.UpdateAndRender = (app_update_and_render *)dlsym(Result.AppCodeSO, "AppUpdateAndRender");

        Result.IsValid = Result.UpdateAndRender;
    }

    if (!Result.IsValid) {
        Result.UpdateAndRender = 0;
    }

    return Result;
}
internal void LinuxUnloadAppCode(linux_app_code *AppCode) {
    if (AppCode->AppCodeSO) {
        dlclose(AppCode->AppCodeSO);
    }

    AppCode->IsValid = false;
    AppCode->UpdateAndRender = 0;
}

internal void LinuxResizeTerminalBuffer(linux_offscreen_buffer *Buffer, int Width, int Height) {

    // TODO: (marco) Bulletproof this
    // maybe not free first but later
    if (Buffer->Memory) {
        munmap(Buffer->Memory, Buffer->Size);
    }

    Buffer->Width = Width;
    Buffer->Height = Height;
    Buffer->BytesPerPixel = sizeof(chtype);

    Buffer->Size = Buffer->BytesPerPixel * Buffer->Width * Buffer->Height;
    Buffer->Memory = mmap(NULL, Buffer->Size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

    Buffer->Pitch = Buffer->Width * Buffer->BytesPerPixel;
}

// TODO: (marco) This actually uses nCurses to write to the terminal line by line. line is more optimized then cell I believe. Check this maybe?
internal void LinuxPresentBuffer(linux_offscreen_buffer *Buffer, int Width, int Height) {
    erase();
    uint8_t *BufferRow = (uint8_t *)Buffer->Memory;
    chtype TargetRow[Width];

    for (int y = 0; y < Height; ++y) {
        uint32_t *Cell = (uint32_t *)BufferRow;

        for (int x = 0; x < Width; ++x) {
            uint8_t R_8 = (uint8_t)((*Cell >> 16) & 0xFF);
            uint8_t G_8 = (uint8_t)((*Cell >> 8) & 0xFF);
            uint8_t B_8 = (uint8_t)((*Cell) & 0xFF);

            // NOTE: (marco): nCurses uses a range between 0...1000 for RGB
            short R = (short)(R_8 * 1000 / 255);
            short G = (short)(G_8 * 1000 / 255);
            short B = (short)(B_8 * 1000 / 255);

            init_color(x + 16, R, G, B);
            init_pair(x + 1, x + 16, x + 16);

            TargetRow[x] = ' ' | COLOR_PAIR(x + 1);
            Cell++;
        }
        mvaddchnstr(y, 0, TargetRow, Width);

        BufferRow += Buffer->Pitch;
    }

    refresh();
}

internal void LinuxProcessKeyboardButton(app_key_state *OldState, app_key_state *NewState, int KeyPressed, int KeyExpected) {
    NewState->EndedDown = (KeyPressed == KeyExpected);
    NewState->HalfTransitionCount = OldState->EndedDown != NewState->EndedDown ? 1 : 0;
}

internal void
LinuxSignalHandler(int Signo, siginfo_t *Info, void *Context) {
    switch (Signo) {
    case SIGWINCH:
        GlobalResizeRequested = 1;
        break;
    case SIGINT:
    case SIGHUP:
    case SIGTERM:
        // TODO: (marco) Handle this with a message to the user, maybe differntly per type?
        GlobalRunning = 0;
        break;
    }
}

inline void LinuxSleepNs(uint64_t NanoSeconds) {
    struct timespec remaining, time_value;
    remaining.tv_sec = (time_t)(NanoSeconds / 1000000000LL);
    remaining.tv_nsec = (long)(NanoSeconds % 1000000000LL);

    time_value.tv_sec = remaining.tv_sec;
    time_value.tv_nsec = remaining.tv_nsec;
    nanosleep(&time_value, &remaining);
}

inline int64_t LinuxGetWallClock() {
    int64_t Result;
    struct timespec TimeParts = { };
    clock_gettime(CLOCK_MONOTONIC, &TimeParts);
    Result = TimeParts.tv_sec * 1000000000LL + TimeParts.tv_nsec;
    return Result;
}

inline float LinuxGetSecondsElapsed(int64_t Start, int64_t End) {
    float Result;
    int64_t NsPerFrame = End - Start;
    Result = (float)NsPerFrame / 1000000000.0f;
    return Result;
}

linux_app_code App = LinuxLoadAppCode();
uint32_t LoadCounter = 0;

int main() {

    if (LoadCounter++ > 120) {
        LinuxUnloadAppCode(&App);
        App = LinuxLoadAppCode();
        LoadCounter = 0;
    }

    linux_app_code App = LinuxLoadAppCode();
    struct sigaction Sa = { };
    Sa.sa_sigaction = LinuxSignalHandler;
    Sa.sa_flags = SA_SIGINFO;

    int KeyPressed;

    // TODO: (marco) How do we reliably query this on Linux?
    int MonitorRefreshHz = 60;
    int AppUpdateHz = MonitorRefreshHz / 2;
    float TargetSecondsElapsedPerFrame = 1.0f / (float)AppUpdateHz;

    sigaction(SIGINT, &Sa, NULL);
    sigaction(SIGTERM, &Sa, NULL);
    sigaction(SIGHUP, &Sa, NULL);
    sigaction(SIGWINCH, &Sa, NULL);

    ESCDELAY = 25;
    setenv("TERM", "xterm-256color", 0);
    initscr();
    start_color();
    raw();
    noecho();
    nodelay(stdscr, TRUE);
    keypad(stdscr, TRUE);
    curs_set(0);

    if (has_colors() && can_change_color()) {

        // TODO:(marco) Take this out and replace with a function, a clamp to ensure valid parameter
        // and a struct possible defined in header file.
        struct winsize WindowSize = { };
        if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &WindowSize) == 0) {

            resizeterm(WindowSize.ws_row, WindowSize.ws_col);
            LinuxResizeTerminalBuffer(&GlobalBackbuffer, WindowSize.ws_col, WindowSize.ws_row);

            GlobalRunning = 1;

#if POKECALC_INTERNAL
            void *BaseAddress = (void *)Terabytes(2);
#else
            void *BaseAddress = 0;
#endif
            app_memory AppMemory = { };
            AppMemory.PermanentStorageSize = Megabytes(64);
            AppMemory.TransientStorageSize = Gigabytes(2);
            AppMemory.DEBUGPlatformFreeFileMemory = DEBUGPlatformFreeFileMemory;
            AppMemory.DEBUGPlatformReadEntireFile = DEBUGPlatformReadEntireFile;
            AppMemory.DEBUGPlatformWriteEntireFile = DEBUGPlatformWriteEntireFile;

            uint64_t TotalSize = AppMemory.PermanentStorageSize + AppMemory.TransientStorageSize;
            AppMemory.PermanentStorage = mmap(
                BaseAddress,
                TotalSize,
                PROT_READ | PROT_WRITE,
                MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE,
                -1,
                0);

            AppMemory.TransientStorage = (uint8_t *)AppMemory.PermanentStorage + AppMemory.PermanentStorageSize;

            if (AppMemory.PermanentStorage && AppMemory.TransientStorage) {

                app_keyboard_input Input[2] = { };
                app_keyboard_input *NewInput = &Input[0];
                app_keyboard_input *OldInput = &Input[1];

                uint64_t LastCycleCount = rdtsc();
                int64_t LastTime = LinuxGetWallClock();
                while (GlobalRunning) {

                    if (GlobalResizeRequested) {
                        GlobalResizeRequested = 0;

                        ioctl(STDOUT_FILENO, TIOCGWINSZ, &WindowSize);
                        if (WindowSize.ws_row > 0 && WindowSize.ws_col > 0) {
                            resizeterm(WindowSize.ws_row, WindowSize.ws_col);
                            LinuxResizeTerminalBuffer(&GlobalBackbuffer, WindowSize.ws_col, WindowSize.ws_row);
                        }
                        else {
                            // TODO: (marco) logging
                        }
                    }

                    app_keyboard_input *OldKeyboard = OldInput;
                    app_keyboard_input *NewKeyboard = NewInput;

                    KeyPressed = getch();

                    if (KeyPressed == 'q') {
                        GlobalRunning = 0;
                    }
                    else if (KeyPressed == 27) {
                        nodelay(stdscr, TRUE);

                        int next = getch();
                        if (next == ERR) {
                            // NOTE: (marco) real esc is pressed - handled below
                        }

                        else {
                            ungetch(next);
                            ungetch(27);
                        }
                    }
                    LinuxProcessKeyboardButton(&OldKeyboard->Up, &NewKeyboard->Up, KeyPressed, KEY_UP);
                    LinuxProcessKeyboardButton(&OldKeyboard->Down, &NewKeyboard->Down, KeyPressed, KEY_DOWN);
                    LinuxProcessKeyboardButton(&OldKeyboard->Left, &NewKeyboard->Left, KeyPressed, KEY_LEFT);
                    LinuxProcessKeyboardButton(&OldKeyboard->Right, &NewKeyboard->Right, KeyPressed, KEY_RIGHT);
                    LinuxProcessKeyboardButton(&OldKeyboard->Select, &NewKeyboard->Select, KeyPressed, KEY_ENTER);
                    LinuxProcessKeyboardButton(&OldKeyboard->Back, &NewKeyboard->Back, KeyPressed, KEY_BACKSPACE);
                    LinuxProcessKeyboardButton(&OldKeyboard->Help, &NewKeyboard->Help, KeyPressed, KEY_F(1));

                    app_offscreen_buffer Buffer = { };
                    Buffer.Memory = GlobalBackbuffer.Memory;
                    Buffer.Width = GlobalBackbuffer.Width;
                    Buffer.Height = GlobalBackbuffer.Height;
                    Buffer.Pitch = GlobalBackbuffer.Pitch;
                    Buffer.BytesPerPixel = GlobalBackbuffer.BytesPerPixel;

                    if (App.UpdateAndRender) {
                        App.UpdateAndRender(&AppMemory, NewInput, &Buffer);
                    }

                    napms(100);

                    uint64_t EndCycleCount = rdtsc();
                    uint64_t CyclesElapsed = EndCycleCount - LastCycleCount;

                    int64_t WorkTime = LinuxGetWallClock();
                    float WorkSecondsElapsed = LinuxGetSecondsElapsed(LastTime, WorkTime);

                    float SecondsElapsedForFrame = WorkSecondsElapsed;
                    if (SecondsElapsedForFrame < TargetSecondsElapsedPerFrame) {

                        while (SecondsElapsedForFrame < TargetSecondsElapsedPerFrame) {
                            uint64_t SleepNs = (uint64_t)(1000000.0f * (TargetSecondsElapsedPerFrame - SecondsElapsedForFrame));
                            LinuxSleepNs(SleepNs);
                            SecondsElapsedForFrame = LinuxGetSecondsElapsed(LastTime, LinuxGetWallClock());
                        }
                    }
                    else {
                        // TODO: (marco) MISSED A FRAME!!
                        // TODO: (marco) Logging
                    }

                    LinuxPresentBuffer(&GlobalBackbuffer, WindowSize.ws_col, WindowSize.ws_row);
#if 0
                float MsPerFrame = (float)NsPerFrame / 1000000.0f;
                float FPS = 1000.0f / MsPerFrame;
                float MCPF = ((float)CyclesElapsed / (1000.0f * 1000.0f));

            mvprintw(0, 0, "%.02fms/f\n", MsPerFrame);
            mvprintw(1, 0, "%.02ff/s\n", FPS);
            mvprintw(2, 0, "%.02fmc/f\n", MCPF);
            refresh();
#endif

                    app_keyboard_input *Temp = NewInput;
                    NewInput = OldInput;
                    OldInput = Temp;

                    int64_t EndTime = LinuxGetWallClock();
                    LastCycleCount = EndCycleCount;
                    LastTime = EndTime;
                }
            }
            else {
                // TODO: (marco) Logging
            }
        }
        else {
            // TODO:(marco) Logging
        }
    }
    else {
        // TODO:(marco) Logging no colors
    }
    endwin();
    return 0;
}

/*
internal void LinuxInitColors(linux_color_gradient_info *ColorGradientInfo) {
    start_color();
    use_default_colors();

    ColorGradientInfo->ColorBase = GlobalColorBase;
    ColorGradientInfo->ColorSteps = GlobalColorSteps;
    int Base = GlobalColorBase;
    int Steps = GlobalColorSteps;

    if (COLORS < Base + Steps) {
        return;
    }

    for (int i = 0; i < Steps; i++) {
        int Blue = 1000 - (i * 1000 / (Steps - 1));
        int Green = (i * 1000 / (Steps - 1));

        init_color(Base + i, 0, Green, Blue);

        init_pair(
            Base + i,
            COLOR_BLACK,
            Base + i);
    }
}

internal void LinuxUpdateGradient(color_gradient_info *ColorGradientInfo) {
    int Base = ColorGradientInfo->ColorBase;
    int Steps = ColorGradientInfo->ColorSteps;

    for (int i = 0; i < Steps; i++) {
        int Blue = 1000 - (ColorGradientInfo->Blue[i] * 1000 / (Steps - 1));
        int Green = (ColorGradientInfo->Green[i] * 1000 / (Steps - 1));

        init_color(Base + i, 0, Green, Blue);

        init_pair(
            Base + i,
            COLOR_BLACK,
            Base + i);
    }
}
*/
