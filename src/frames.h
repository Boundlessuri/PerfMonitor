#pragma once
#include <vector>

// Captures per-frame presentation timing directly from the Windows DXGI ETW
// provider. This needs no vendor tool and no elevation, and replaces the OCAT
// capture file as the frame-time source.
class FrameCapture {
public:
    ~FrameCapture();
    bool Start(int pid);
    void Stop();
    bool Active() const { return active_; }
    int Pid() const { return pid_; }
    const wchar_t* LastError() const { return err_; }

    // Appends frame intervals in milliseconds, oldest first.
    void Snapshot(std::vector<double>& outMs);

private:
    bool active_ = false;
    int pid_ = 0;
    const wchar_t* err_ = L"";
};
