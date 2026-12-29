// The DDS formats svrfmt doesn't decode (the PC games' BC4, BC5, BC6H, BC7): drawn by the graphics card into a
// plain picture and read back. Direct3D 11 (the software device serves too).
#pragma once

#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include <cstring>

#include "svrfmt/texture.h"

namespace gpu_dds {

using Microsoft::WRL::ComPtr;
using svrfmt::Bytes;

// The format and data of a 2D DDS's first mip level: false when it is not a block-compressed one.
inline bool Describe(const Bytes& d, DXGI_FORMAT& format, size_t& at, UINT& w, UINT& h) {
  if (d.size() < 128 || std::memcmp(d.data(), "DDS ", 4) != 0) return false;
  h = svrfmt::Le32(&d[12]);
  w = svrfmt::Le32(&d[16]);
  at = 128;
  const uint32_t cc = svrfmt::Le32(&d[84]);
  auto is = [&](const char* s) { return cc == svrfmt::Le32(reinterpret_cast<const uint8_t*>(s)); };
  if (is("DXT1")) format = DXGI_FORMAT_BC1_UNORM;
  else if (is("DXT3")) format = DXGI_FORMAT_BC2_UNORM;
  else if (is("DXT5")) format = DXGI_FORMAT_BC3_UNORM;
  else if (is("ATI1") || is("BC4U")) format = DXGI_FORMAT_BC4_UNORM;
  else if (is("ATI2") || is("BC5U")) format = DXGI_FORMAT_BC5_UNORM;
  else if (is("DX10") && d.size() >= 148) {
    at = 148;
    switch (svrfmt::Le32(&d[128])) {  // the sRGB kinds are read as they are stored
      case 70: case 71: case 72: format = DXGI_FORMAT_BC1_UNORM; break;
      case 73: case 74: case 75: format = DXGI_FORMAT_BC2_UNORM; break;
      case 76: case 77: case 78: format = DXGI_FORMAT_BC3_UNORM; break;
      case 79: case 80: format = DXGI_FORMAT_BC4_UNORM; break;
      case 82: case 83: format = DXGI_FORMAT_BC5_UNORM; break;
      case 94: case 95: format = DXGI_FORMAT_BC6H_UF16; break;
      case 96: format = DXGI_FORMAT_BC6H_SF16; break;
      case 97: case 98: case 99: format = DXGI_FORMAT_BC7_UNORM; break;
      default: return false;
    }
  } else {
    return false;
  }
  return w && h && w <= 8192 && h <= 8192;
}

inline bool Decode(ID3D11Device* device, const Bytes& dds, svrfmt::Image& out) {
  DXGI_FORMAT format{};
  size_t at = 0;
  UINT w = 0, h = 0;
  if (!device || !Describe(dds, format, at, w, h)) return false;
  const bool half = format == DXGI_FORMAT_BC1_UNORM || format == DXGI_FORMAT_BC4_UNORM;
  const UINT pitch = (w + 3) / 4 * (half ? 8 : 16);
  if (at + size_t(pitch) * ((h + 3) / 4) > dds.size()) return false;

  // A block-compressed texture's size is a whole number of blocks: the picture is its top left corner.
  D3D11_TEXTURE2D_DESC td{(w + 3) & ~3u, (h + 3) & ~3u, 1, 1, format, {1, 0}, D3D11_USAGE_DEFAULT,
                          D3D11_BIND_SHADER_RESOURCE, 0, 0};
  const D3D11_SUBRESOURCE_DATA init{&dds[at], pitch, 0};
  ComPtr<ID3D11Texture2D> in, target, staging;
  ComPtr<ID3D11ShaderResourceView> view;
  ComPtr<ID3D11RenderTargetView> rtv;
  if (FAILED(device->CreateTexture2D(&td, &init, &in)) ||
      FAILED(device->CreateShaderResourceView(in.Get(), nullptr, &view)))
    return false;
  D3D11_TEXTURE2D_DESC rd{w, h, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT,
                          D3D11_BIND_RENDER_TARGET, 0, 0};
  if (FAILED(device->CreateTexture2D(&rd, nullptr, &target)) ||
      FAILED(device->CreateRenderTargetView(target.Get(), nullptr, &rtv)))
    return false;
  rd.Usage = D3D11_USAGE_STAGING;
  rd.BindFlags = 0;
  rd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  if (FAILED(device->CreateTexture2D(&rd, nullptr, &staging))) return false;

  // One triangle over the target; each pixel loads its own texel.
  static const char kShader[] =
      "Texture2D t : register(t0);"
      "float4 vs(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3 : -1, i == 2 ? -3 : 1, 0, 1); }"
      "float4 ps(float4 p : SV_Position) : SV_Target { return t.Load(int3(p.xy, 0)); }";
  ComPtr<ID3DBlob> vs_code, ps_code;
  ComPtr<ID3D11VertexShader> vs;
  ComPtr<ID3D11PixelShader> ps;
  if (FAILED(D3DCompile(kShader, sizeof(kShader) - 1, nullptr, nullptr, nullptr, "vs", "vs_4_0", 0, 0, &vs_code,
                        nullptr)) ||
      FAILED(D3DCompile(kShader, sizeof(kShader) - 1, nullptr, nullptr, nullptr, "ps", "ps_4_0", 0, 0, &ps_code,
                        nullptr)) ||
      FAILED(device->CreateVertexShader(vs_code->GetBufferPointer(), vs_code->GetBufferSize(), nullptr, &vs)) ||
      FAILED(device->CreatePixelShader(ps_code->GetBufferPointer(), ps_code->GetBufferSize(), nullptr, &ps)))
    return false;
  ComPtr<ID3D11DeviceContext> context;
  device->GetImmediateContext(&context);
  context->ClearState();
  const D3D11_VIEWPORT port{0, 0, float(w), float(h), 0, 1};
  context->RSSetViewports(1, &port);
  context->OMSetRenderTargets(1, rtv.GetAddressOf(), nullptr);
  context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  context->VSSetShader(vs.Get(), nullptr, 0);
  context->PSSetShader(ps.Get(), nullptr, 0);
  context->PSSetShaderResources(0, 1, view.GetAddressOf());
  context->Draw(3, 0);
  context->CopyResource(staging.Get(), target.Get());
  context->ClearState();
  D3D11_MAPPED_SUBRESOURCE map{};
  if (FAILED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &map))) return false;
  out.w = int(w);
  out.h = int(h);
  out.rgba.resize(size_t(w) * h * 4);
  for (UINT y = 0; y < h; ++y)
    std::memcpy(&out.rgba[size_t(y) * w * 4], static_cast<const uint8_t*>(map.pData) + size_t(y) * map.RowPitch,
                size_t(w) * 4);
  context->Unmap(staging.Get(), 0);
  if (format == DXGI_FORMAT_BC4_UNORM || format == DXGI_FORMAT_BC5_UNORM)  // no alpha of their own
    for (size_t i = 3; i < out.rgba.size(); i += 4) out.rgba[i] = 255;
  return true;
}

}  // namespace gpu_dds
