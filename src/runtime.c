#include <windows.h>

/* Current x86 MSVC emits this guard. The supplied CRT predates the helper. */
__declspec(noreturn) void __cdecl __report_rangecheckfailure(void)
{
    RaiseFailFastException(NULL, NULL, 0);
    TerminateProcess(GetCurrentProcess(), (UINT)STATUS_STACK_BUFFER_OVERRUN);
    __assume(0);
}
