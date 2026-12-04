#pragma once

#include "../config/config.h"
#include "../telemetry/telemetry_types.h"
#include <cmath>
#include <cstdio>
#include <string>

namespace hud {

struct ResolvedCustomItem {
    MetricKind kind = MetricKind::Fps;
    bool sameRowAsPrev = false;
    bool available = true;
    std::wstring label;
    std::wstring value;
    std::wstring unit;
    uint32_t labelColorRgb = 0xFFFFFF;
    uint32_t valueColorRgb = 0xF5E22E;
};

inline std::wstring EvalFmtFloat(float v, int dec) {
    wchar_t buf[32] = {};
    if (dec <= 0) swprintf(buf, 32, L"%d", static_cast<int>(std::lround(v)));
    else if (dec == 1) swprintf(buf, 32, L"%.1f", v);
    else swprintf(buf, 32, L"%.2f", v);
    return buf;
}

inline std::wstring EvalFmtSession(uint32_t secs) {
    uint32_t h = secs / 3600, m = (secs % 3600) / 60, s = secs % 60;
    wchar_t buf[24] = {};
    if (h > 0) swprintf(buf, 24, L"%u:%02u", h, m);
    else swprintf(buf, 24, L"%02u:%02u", m, s);
    return buf;
}

inline bool IsGpuMetric(MetricKind k) {
    return k == MetricKind::GpuUsage || k == MetricKind::GpuTemp || k == MetricKind::GpuHotspot ||
           k == MetricKind::GpuClock || k == MetricKind::GpuMemClock || k == MetricKind::GpuPower ||
           k == MetricKind::GpuVramMb || k == MetricKind::GpuVramGb || k == MetricKind::GpuFan;
}

inline bool IsCpuMetric(MetricKind k) {
    return k == MetricKind::CpuUsage || k == MetricKind::CpuTemp ||
           k == MetricKind::CpuClock || k == MetricKind::CpuPower;
}

inline std::wstring ResolveItemLabel(const CustomHudItem& it, const TelemetrySnapshot& snap) {
    if (it.kind == MetricKind::Spacer) return {};
    if (it.kind == MetricKind::CategoryHeader) {
        return it.customLabel.empty() ? L"KATEGORIA" : it.customLabel;
    }
    switch (it.labelMode) {
        case LabelMode::Hidden:
            return {};
        case LabelMode::Custom:
            return it.customLabel.empty() ? GetMetricDefaultLabel(it.kind) : it.customLabel;
        case LabelMode::HardwareName: {
            if (IsGpuMetric(it.kind)) {
                std::wstring g = ShortenHardwareName(snap.gpuName);
                return g.empty() ? L"GPU" : g;
            }
            if (IsCpuMetric(it.kind)) {
                std::wstring c = ShortenHardwareName(snap.cpuName);
                return c.empty() ? L"CPU" : c;
            }
            if (it.kind == MetricKind::ProcessName && !snap.activeProcess.empty()) {
                return snap.activeProcess;
            }
            return GetMetricDefaultLabel(it.kind);
        }
        case LabelMode::Default:
        default:
            return GetMetricDefaultLabel(it.kind);
    }
}

inline ResolvedCustomItem EvaluateCustomItem(const CustomHudItem& it,
                                             const TelemetrySnapshot& snap,
                                             const AppConfig& cfg,
                                             bool previewFallback = false) {
    ResolvedCustomItem r{};
    r.kind = it.kind;
    r.sameRowAsPrev = it.sameRowAsPrev;
    r.labelColorRgb = it.labelColorRgb;
    r.valueColorRgb = it.valueColorRgb;
    r.label = ResolveItemLabel(it, snap);

    auto u = [&](const wchar_t* s) -> std::wstring { return cfg.showUnits ? std::wstring(s) : L""; };
    auto dynTemp = [&](float t, float w, float c) -> uint32_t {
        if (!it.dynamicValueColor) return it.valueColorRgb;
        if (t >= c) return 0xFB4C56;
        if (t >= w) return 0xFBBF24;
        return 0x34D399;
    };

    switch (it.kind) {
        case MetricKind::Spacer:
        case MetricKind::CategoryHeader:
        case MetricKind::FrametimeGraph:
            r.available = true;
            return r;

        case MetricKind::CpuUsage:
            r.available = snap.hasCpuUsage || previewFallback;
            r.value = snap.hasCpuUsage ? EvalFmtFloat(snap.cpuUsagePct, 0) : L"38";
            r.unit = u(L"%");
            break;
        case MetricKind::CpuTemp:
            r.available = snap.hasCpuTemp || previewFallback;
            r.value = snap.hasCpuTemp ? EvalFmtFloat(snap.cpuTempC, 0) : L"61";
            r.unit = u(L"°C");
            r.valueColorRgb = dynTemp(snap.hasCpuTemp ? snap.cpuTempC : 61.0f, cfg.cpuWarnTemp, cfg.cpuCritTemp);
            break;
        case MetricKind::CpuClock:
            r.available = snap.hasCpuClock || previewFallback;
            r.value = snap.hasCpuClock ? std::to_wstring(snap.cpuClockMhz) : L"5220";
            r.unit = u(L"MHz");
            break;
        case MetricKind::CpuPower:
            r.available = snap.hasCpuPower || previewFallback;
            r.value = snap.hasCpuPower ? EvalFmtFloat(snap.cpuPowerW, 1) : L"68.4";
            r.unit = u(L"W");
            break;
        case MetricKind::RamMb:
            r.available = (snap.ramTotalGb > 0.1f) || previewFallback;
            r.value = (snap.ramTotalGb > 0.1f)
                          ? std::to_wstring(static_cast<uint32_t>(std::lround(snap.ramUsedGb * 1024.0f)))
                          : L"16128";
            r.unit = u(L"MB");
            break;
        case MetricKind::RamGb:
            r.available = (snap.ramTotalGb > 0.1f) || previewFallback;
            r.value = (snap.ramTotalGb > 0.1f) ? EvalFmtFloat(snap.ramUsedGb, 1) : L"15.8";
            r.unit = u(L"GB");
            break;
        case MetricKind::GpuUsage:
            r.available = snap.hasGpuUsage || previewFallback;
            r.value = snap.hasGpuUsage ? EvalFmtFloat(snap.gpuUsagePct, 0) : L"89";
            r.unit = u(L"%");
            break;
        case MetricKind::GpuTemp:
            r.available = snap.hasGpuTemp || previewFallback;
            r.value = snap.hasGpuTemp ? EvalFmtFloat(snap.gpuTempC, 0) : L"62";
            r.unit = u(L"°C");
            r.valueColorRgb = dynTemp(snap.hasGpuTemp ? snap.gpuTempC : 62.0f, cfg.gpuWarnTemp, cfg.gpuCritTemp);
            break;
        case MetricKind::GpuHotspot:
            r.available = snap.hasGpuHotspot || previewFallback;
            r.value = snap.hasGpuHotspot ? EvalFmtFloat(snap.gpuHotspotC, 0) : L"74";
            r.unit = u(L"°C");
            r.valueColorRgb = dynTemp(snap.hasGpuHotspot ? snap.gpuHotspotC : 74.0f, cfg.gpuWarnTemp + 12.0f, cfg.gpuCritTemp + 14.0f);
            break;
        case MetricKind::GpuClock:
            r.available = snap.hasGpuClock || previewFallback;
            r.value = snap.hasGpuClock ? std::to_wstring(snap.gpuClockMhz) : L"2895";
            r.unit = u(L"MHz");
            break;
        case MetricKind::GpuMemClock:
            r.available = snap.hasGpuMemClock || previewFallback;
            r.value = snap.hasGpuMemClock ? std::to_wstring(snap.gpuMemClockMhz) : L"14801";
            r.unit = u(L"MHz");
            break;
        case MetricKind::GpuPower:
            r.available = snap.hasGpuPower || previewFallback;
            r.value = snap.hasGpuPower ? EvalFmtFloat(snap.gpuPowerW, 1) : L"215.4";
            r.unit = u(L"W");
            break;
        case MetricKind::GpuVramMb:
            r.available = snap.hasGpuVram || previewFallback;
            r.value = snap.hasGpuVram
                          ? std::to_wstring(static_cast<uint32_t>(std::lround(snap.gpuVramUsedGb * 1024.0f)))
                          : L"6881";
            r.unit = u(L"MB");
            break;
        case MetricKind::GpuVramGb:
            r.available = snap.hasGpuVram || previewFallback;
            r.value = snap.hasGpuVram ? EvalFmtFloat(snap.gpuVramUsedGb, 1) : L"6.7";
            r.unit = u(L"GB");
            break;
        case MetricKind::GpuFan:
            r.available = snap.hasGpuFan || previewFallback;
            r.value = snap.hasGpuFan ? std::to_wstring(snap.gpuFanPct) : L"35";
            r.unit = u(L"%");
            break;
        case MetricKind::Fps:
            r.available = true;
            r.value = snap.hasFrames ? EvalFmtFloat(snap.fps, 0) : (previewFallback ? L"144" : L"--");
            r.unit = u(L"FPS");
            if (it.dynamicValueColor && snap.hasFrames) r.valueColorRgb = snap.dynamicAccentRgb;
            break;
        case MetricKind::AvgFps:
            r.available = true;
            r.value = snap.hasFrames ? EvalFmtFloat(snap.avgFps, 0) : (previewFallback ? L"138" : L"--");
            r.unit = u(L"FPS");
            break;
        case MetricKind::Fps1Low:
            r.available = true;
            r.value = snap.hasFrames ? EvalFmtFloat(snap.fps1Low, 0) : (previewFallback ? L"112" : L"--");
            r.unit = u(L"FPS");
            break;
        case MetricKind::Fps01Low:
            r.available = true;
            r.value = snap.hasFrames ? EvalFmtFloat(snap.fps01Low, 0) : (previewFallback ? L"94" : L"--");
            r.unit = u(L"FPS");
            break;
        case MetricKind::FrametimeMs:
            r.available = true;
            r.value = snap.hasFrames ? EvalFmtFloat(snap.frametimeMs, 1) : (previewFallback ? L"6.9" : L"--");
            r.unit = u(L"ms");
            break;
        case MetricKind::ProcessName:
            r.available = !snap.activeProcess.empty() || previewFallback;
            r.value = !snap.activeProcess.empty() ? snap.activeProcess : L"Cyberpunk2077";
            break;
        case MetricKind::Clock:
            r.available = !snap.clockText.empty() || previewFallback;
            r.value = !snap.clockText.empty() ? snap.clockText : L"02:20";
            break;
        case MetricKind::SessionTime:
            r.available = true;
            r.value = EvalFmtSession(snap.sessionSeconds > 0 ? snap.sessionSeconds : (previewFallback ? 2540 : 0));
            break;
        case MetricKind::Battery:
            r.available = snap.hasBattery || previewFallback;
            r.value = snap.hasBattery ? ((snap.batteryCharging ? L"+" : L"") + std::to_wstring(snap.batteryPct)) : L"84";
            r.unit = u(L"%");
            break;
        case MetricKind::Bottleneck:
            r.available = !snap.bottleneckTag.empty() || previewFallback;
            r.value = !snap.bottleneckTag.empty() ? snap.bottleneckTag : L"GPU-LIM";
            break;
    }
    return r;
}

} // namespace hud
