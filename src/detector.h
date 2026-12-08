#pragma once

#include "common.h"
#include "config.h"

#include <memory>
#include <string>

namespace aiaim {

class Detector {
public:
    virtual ~Detector() = default;
    virtual bool load(const ModelConfig& cfg, std::string& error) = 0;
    virtual bool detect(const Frame& frame, DetectionResult& out) = 0;
    virtual bool ready() const = 0;
    virtual const std::string& name() const = 0;
};

std::unique_ptr<Detector> createDetector(const ModelConfig& cfg, std::string& error);

}  // namespace aiaim
