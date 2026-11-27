#include <d3d11.h>
#include <dxgi1_2.h>
#include <windows.h>
#include <wrl/client.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

using Microsoft::WRL::ComPtr;

void Check(HRESULT status, const char* stage) {
  if (FAILED(status)) {
    std::fprintf(stderr, "%s failed: 0x%08lX\n", stage,
                 static_cast<unsigned long>(status));
    throw std::runtime_error(stage);
  }
}

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  try {
    SetProcessDPIAware();
    const auto window = reinterpret_cast<HWND>(_strtoui64(argv[1], nullptr, 0));
    RECT bounds{};
    if (!GetWindowRect(window, &bounds)) return 2;

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    Check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                            D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                            D3D11_SDK_VERSION, &device, nullptr, &context),
          "D3D11CreateDevice");
    ComPtr<IDXGIDevice> dxgi;
    Check(device.As(&dxgi), "IDXGIDevice");
    ComPtr<IDXGIAdapter> adapter;
    Check(dxgi->GetAdapter(&adapter), "DXGI adapter");
    ComPtr<IDXGIOutput> output;
    Check(adapter->EnumOutputs(0, &output), "DXGI output");
    DXGI_OUTPUT_DESC desc{};
    Check(output->GetDesc(&desc), "DXGI output description");
    if (desc.Monitor != MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) ||
        desc.Rotation != DXGI_MODE_ROTATION_IDENTITY) {
      throw std::runtime_error("unexpected monitor or monitor rotation");
    }
    ComPtr<IDXGIOutput1> output1;
    Check(output.As(&output1), "IDXGIOutput1");
    ComPtr<IDXGIOutputDuplication> duplication;
    Check(output1->DuplicateOutput(device.Get(), &duplication), "DuplicateOutput");

    const long x = bounds.left + (bounds.right - bounds.left) / 2 -
                   desc.DesktopCoordinates.left;
    const long top = bounds.top + (bounds.bottom - bounds.top) * 4 / 10 -
                     desc.DesktopCoordinates.top;
    const long bottom = bounds.top + (bounds.bottom - bounds.top) * 8 / 10 -
                        desc.DesktopCoordinates.top;
    if (x < 0 || top < 0 || bottom <= top ||
        x >= desc.DesktopCoordinates.right - desc.DesktopCoordinates.left ||
        bottom > desc.DesktopCoordinates.bottom - desc.DesktopCoordinates.top) {
      throw std::runtime_error("sample outside monitor");
    }

    D3D11_TEXTURE2D_DESC stagingDesc{};
    stagingDesc.Width = 1;
    stagingDesc.Height = bottom - top;
    stagingDesc.MipLevels = stagingDesc.ArraySize = stagingDesc.SampleDesc.Count = 1;
    stagingDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    stagingDesc.Usage = D3D11_USAGE_STAGING;
    stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging;
    Check(device->CreateTexture2D(&stagingDesc, nullptr, &staging), "staging texture");

    const D3D11_BOX sample{static_cast<UINT>(x), static_cast<UINT>(top), 0,
                         static_cast<UINT>(x + 1), static_cast<UINT>(bottom), 1};
    LARGE_INTEGER frequency{};
    QueryPerformanceFrequency(&frequency);
    auto previousHash = uint64_t{0};
    auto previousPresent = int64_t{0};
    const auto end = GetTickCount64() + std::strtoul(argv[2], nullptr, 10);
    std::puts("present_qpc,changed_ms,accumulated_frames");
    std::fflush(stdout);
    while (GetTickCount64() < end) {
      DXGI_OUTDUPL_FRAME_INFO frame{};
      ComPtr<IDXGIResource> resource;
      const HRESULT result = duplication->AcquireNextFrame(100, &frame, &resource);
      if (result == DXGI_ERROR_WAIT_TIMEOUT) continue;
      Check(result, "AcquireNextFrame");
      if (frame.LastPresentTime.QuadPart > 0) {
        ComPtr<ID3D11Texture2D> image;
        Check(resource.As(&image), "desktop texture");
        context->CopySubresourceRegion(staging.Get(), 0, 0, 0, 0, image.Get(), 0, &sample);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        Check(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Map");
        uint64_t hash = 14695981039346656037ull;
        const auto* bytes = static_cast<const uint8_t*>(mapped.pData);
        for (UINT row = 0; row < stagingDesc.Height; ++row) {
          const auto* pixel = bytes + row * mapped.RowPitch;
          for (int channel = 0; channel < 3; ++channel) {
            hash ^= pixel[channel];
            hash *= 1099511628211ull;
          }
        }
        context->Unmap(staging.Get(), 0);
        if (hash != previousHash) {
          const auto current = frame.LastPresentTime.QuadPart;
          const double interval = previousPresent
              ? (current - previousPresent) * 1000.0 / frequency.QuadPart : 0;
          std::printf("%lld,%.4f,%u\n", current, interval, frame.AccumulatedFrames);
          previousHash = hash;
          previousPresent = current;
        }
      }
      Check(duplication->ReleaseFrame(), "ReleaseFrame");
    }
  } catch (const std::exception& error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
  }
}
