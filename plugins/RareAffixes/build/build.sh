set -eu
: "${D2RL_SDK_INCLUDE:?Set D2RL_SDK_INCLUDE to the ABI 4 SDK include directory}"
g++ -S ../RareAffixes.cpp -I. -I"$D2RL_SDK_INCLUDE" -D__cdecl= -std=c++20 -mabi=ms -fshort-wchar -O2 -mno-red-zone -fno-exceptions -fno-rtti -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-stack-protector -fno-builtin -maccumulate-outgoing-args -o plugin.s
python assemble.py plugin.s plugin.obj
python assemble.py metadata.s abi.obj
. ./imports.sh
make_imports KERNEL32 GetLastError SetLastError TlsAlloc TlsFree TlsSetValue TlsGetValue GetModuleHandleW GetProcAddress VirtualQuery VirtualProtect FlushInstructionCache GetCurrentProcess
ld -mi386pep --dll --entry DllMain --dynamicbase --nxcompat --image-base 0x180000000 --no-insert-timestamp -s plugin.obj abi.obj plugin.def KERNEL32.a -o R3niRareAffixes.dll
python check_preview_table.py R3niRareAffixes.dll
