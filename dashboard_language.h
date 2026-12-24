#pragma once
// FSD Lite has one embedded language, independent of previous NVS state.
static void httpDashboardLanguageStats() {
  server.send(200, "application/json", "{\"ok\":true,\"language\":\"zh-CN\"}");
}
