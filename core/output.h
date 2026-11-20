// Форматирование решённой части контура по правилам D-009.
#pragma once

#include "contour2.h"

#include <string>
#include <vector>

namespace contour {

// Форматирует решённую часть контура. Обход останавливается на первом
// Multiple или Underdetermined; этот блок и последующие не выводятся.
std::vector<std::string> formatContour(const Contour2 &contour);

}  // namespace contour
