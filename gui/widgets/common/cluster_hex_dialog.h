#pragma once

#include <cstdint>

namespace logic { class FsHandler; }
class QWidget;

void showClusterHexDialog(QWidget* parent, logic::FsHandler& handler, uint64_t cluster);
