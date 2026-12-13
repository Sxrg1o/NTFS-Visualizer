// Windows: only administrators can open a volume (\\.\E:). The application
// relaunches itself with the "runas" verb, which shows the UAC prompt; that
// elevated copy (run_elevated_helper) opens the volume read-only, duplicates the
// handle into this process and exits, returning the handle's value as its exit
// code. This process never runs elevated.
#include "platform/device_access.h"

#include <windows.h>
#include <objbase.h>
#include <shellapi.h>

#include <cwchar>
#include <vector>

namespace platform {

namespace {

const wchar_t kHelperFlag[] = L"--open-volume";
// Helper exit code: the handle (in this process) on success, else this bit + the Win32 error
constexpr DWORD kFailureBit = 0x80000000u;

bool is_volume_path(const std::wstring& path) {
    return path.rfind(L"\\\\.\\", 0) == 0;
}

std::wstring widen(const std::string& text) {
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    if (length <= 0) return std::wstring(text.begin(), text.end());
    std::wstring wide(static_cast<size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, wide.data(), length);
    wide.resize(static_cast<size_t>(length - 1));
    return wide;
}

std::string win32_message(DWORD code) {
    char* buffer = nullptr;
    const DWORD length = FormatMessageA(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, code, 0, reinterpret_cast<char*>(&buffer), 0, nullptr);
    std::string text = length ? std::string(buffer, length) : "error " + std::to_string(code);
    if (buffer) LocalFree(buffer);
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == '.')) text.pop_back();
    return text;
}

GrantResult not_granted(GrantStatus status, const std::string& message) {
    GrantResult result;
    result.status = status;
    result.message = message;
    return result;
}

} // namespace

GrantResult request_device_access(const std::string& path, void* parent_window) {
    const std::wstring device = widen(path);
    if (!is_volume_path(device)) return not_granted(GrantStatus::Unavailable, "not a volume path");

    std::vector<wchar_t> exe(32768);
    const DWORD exe_length = GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size()));
    if (exe_length == 0 || exe_length >= exe.size()) {
        return not_granted(GrantStatus::Unavailable, "cannot find the application's executable");
    }
    const std::wstring parameters = std::wstring(kHelperFlag) + L" \"" + device + L"\" " +
                                    std::to_wstring(GetCurrentProcessId());

    // ShellExecuteEx may use COM; this runs on a worker thread
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    SHELLEXECUTEINFOW info = {};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    info.hwnd = static_cast<HWND>(parent_window);
    info.lpVerb = L"runas";
    info.lpFile = exe.data();
    info.lpParameters = parameters.c_str();
    info.nShow = SW_HIDE;
    const BOOL launched = ShellExecuteExW(&info);
    const DWORD launch_error = GetLastError();
    if (SUCCEEDED(com)) CoUninitialize();

    if (!launched) {
        if (launch_error == ERROR_CANCELLED) return not_granted(GrantStatus::Cancelled, "");
        return not_granted(GrantStatus::Failed, win32_message(launch_error));
    }
    if (!info.hProcess) return not_granted(GrantStatus::Failed, "the elevated helper did not start");

    WaitForSingleObject(info.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(info.hProcess, &code);
    CloseHandle(info.hProcess);

    if (code == 0 || (code & kFailureBit)) {
        return not_granted(GrantStatus::Failed, win32_message(code & ~kFailureBit));
    }
    GrantResult result;
    result.status = GrantStatus::Granted;
    result.grant = std::make_shared<DeviceGrant>(path, reinterpret_cast<HANDLE>(static_cast<uintptr_t>(code)), true);
    return result;
}

bool run_elevated_helper(int* exit_code) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return false;
    if (argc != 4 || std::wcscmp(argv[1], kHelperFlag) != 0) {
        LocalFree(argv);
        return false;
    }

    // Only volumes, only for reading
    DWORD result = kFailureBit | ERROR_INVALID_PARAMETER;
    const std::wstring device = argv[2];
    const DWORD parent_pid = std::wcstoul(argv[3], nullptr, 10);
    if (is_volume_path(device) && parent_pid != 0) {
        HANDLE volume = CreateFileW(device.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                    nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (volume == INVALID_HANDLE_VALUE) {
            result = kFailureBit | GetLastError();
        } else {
            HANDLE parent = OpenProcess(PROCESS_DUP_HANDLE, FALSE, parent_pid);
            if (!parent) {
                result = kFailureBit | GetLastError();
            } else {
                HANDLE target = nullptr;
                if (DuplicateHandle(GetCurrentProcess(), volume, parent, &target, 0, FALSE, DUPLICATE_SAME_ACCESS)) {
                    result = static_cast<DWORD>(reinterpret_cast<uintptr_t>(target));
                } else {
                    result = kFailureBit | GetLastError();
                }
                CloseHandle(parent);
            }
            CloseHandle(volume);
        }
    }
    LocalFree(argv);
    *exit_code = static_cast<int>(result);
    return true;
}

} // namespace platform
