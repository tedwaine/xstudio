// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <list>
#include <memory>
#include <string>

#include "xstudio/utility/media_container.hpp"
#include "xstudio/utility/frame_rate.hpp"
#include "xstudio/utility/json_store.hpp"
#include "xstudio/utility/uuid.hpp"

namespace xstudio {
namespace subset {
    
class Subset : public utility::MediaContainer {
  public:
    Subset(
        const std::string &name   = "Subset",
        const std::string &type   = "Subset",
        const utility::Uuid &uuid = utility::Uuid::generate());
    Subset(const utility::JsonStore &jsn);

    ~Subset() override = default;

    [[nodiscard]] utility::JsonStore serialise() const override;

  private:
};
} // namespace subset
} // namespace xstudioß
    
