// SPDX-License-Identifier: GPL-2.0-or-later
// GemRB core/Holder.h: GemRB's intrusive refcounted pointer; the port uses shared_ptr.
#pragma once

#include <memory>
#include <utility>

namespace ie {

template<class T>
using Holder = std::shared_ptr<T>;
template<class T, class... ARGS>
Holder<T> MakeHolder(ARGS&&... args) { return std::make_shared<T>(std::forward<ARGS>(args)...); }

} // namespace ie
