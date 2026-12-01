#pragma once
#include <string>

#include "nem/JsPort.h"
#include "nem/core/Editor.h"

namespace nem::app {
int drive(const std::wstring& script, const std::wstring& out, const core::EditorConfig& config, js::JsHost& host);
}
