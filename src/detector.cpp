#include "detector.h"

#include "onnxruntime_cxx_api.h"
#ifdef AIAIM_USE_DML
#include "dml_provider_factory.h"
#endif

#include <filesystem>
#include <numeric>

namespace aiaim {

namespace {

std::wstring toWide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

}  // namespace

class OnnxDetector final : public Detector {
public:
    bool load(const ModelConfig& cfg, std::string& error) override {
        cfg_ = cfg;
        name_ = std::filesystem::path(cfg.path).filename().string();
        try {
            if (!std::filesystem::exists(cfg.path)) {
                error = "model not found: " + cfg.path;
                return false;
            }

            const std::wstring wpath = toWide(std::filesystem::absolute(cfg.path).string());
            auto makeOptions = [&]() {
                Ort::SessionOptions opts;
                opts.SetIntraOpNumThreads(std::max(1, cfg.threads));
                opts.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
                opts.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
                return opts;
            };

            bool loaded = false;
#ifdef AIAIM_USE_DML
            try {
                auto dmlOpts = makeOptions();
                Ort::ThrowOnError(OrtSessionOptionsAppendExecutionProvider_DML(dmlOpts, 0));
                session_ = std::make_unique<Ort::Session>(env_, wpath.c_str(), dmlOpts);
                provider_ = "DML";
                loaded = true;
            } catch (const std::exception& e) {
                logLine("detector: DirectML unavailable: %s", e.what());
            }
#endif
            if (!loaded) {
                auto cpuOpts = makeOptions();
                session_ = std::make_unique<Ort::Session>(env_, wpath.c_str(), cpuOpts);
                provider_ = "CPU";
            }
            name_ = std::filesystem::path(cfg.path).filename().string() + " [" + provider_ + "]";

            Ort::AllocatorWithDefaultOptions allocator;
            auto inName = session_->GetInputNameAllocated(0, allocator);
            inputName_ = inName.get();
            auto outCount = session_->GetOutputCount();
            for (size_t i = 0; i < outCount; ++i) {
                auto n = session_->GetOutputNameAllocated(i, allocator);
                outputNames_.push_back(n.get());
            }

            auto inShape = session_->GetInputTypeInfo(0).GetTensorTypeAndShapeInfo().GetShape();
            if (inShape.size() != 4) {
                error = "unsupported model input rank";
                return false;
            }
            inputH_ = static_cast<int>(inShape[2] > 0 ? inShape[2] : cfg.input);
            inputW_ = static_cast<int>(inShape[3] > 0 ? inShape[3] : cfg.input);
            if (inputW_ <= 0 || inputH_ <= 0) {
                inputW_ = inputH_ = cfg.input;
            }

            memoryInfo_ = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
            input_.assign(static_cast<size_t>(3) * inputW_ * inputH_, 0.0f);
            ready_ = true;
            logLine("detector: loaded %s (%dx%d, provider=%s)", name_.c_str(), inputW_, inputH_,
                    provider_.c_str());
            return true;
        } catch (const std::exception& e) {
            error = e.what();
            ready_ = false;
            return false;
        }
    }

    bool detect(const Frame& frame, DetectionResult& out) override {
        if (!ready_ || frame.width <= 0 || frame.height <= 0) return false;
        const int64_t t0 = nowMs();
        try {
            preprocess(frame);
            const std::array<int64_t, 4> shape{1, 3, inputH_, inputW_};
            Ort::Value tensor = Ort::Value::CreateTensor<float>(
                memoryInfo_, input_.data(), input_.size(), shape.data(), shape.size());

            const char* inNames[] = {inputName_.c_str()};
            std::vector<const char*> outNames;
            outNames.reserve(outputNames_.size());
            for (const auto& n : outputNames_) outNames.push_back(n.c_str());

            auto outputs = session_->Run(Ort::RunOptions{nullptr}, inNames, &tensor, 1,
                                         outNames.data(), outNames.size());

            out.items.clear();
            out.width = frame.width;
            out.height = frame.height;
            out.ts = frame.ts;
            result_.clear();

            if (outputs.empty()) return false;
            auto info = outputs[0].GetTensorTypeAndShapeInfo();
            const auto dims = info.GetShape();
            const float* data = outputs[0].GetTensorMutableData<float>();
            if (!data) return false;

            if (dims.size() == 3 && dims[2] == 6 && dims[1] <= 1024) {
                parseEndToEnd(data, static_cast<int>(dims[1]), frame);
            } else if (dims.size() == 3 && dims[1] >= 5) {
                parseRaw(data, static_cast<int>(dims[1]), static_cast<int>(dims[2]), frame);
            } else {
                return false;
            }
            out.items = std::move(result_);
            out.inferMs = static_cast<float>(nowMs() - t0);
            return true;
        } catch (const std::exception& e) {
            logLine("detector: infer error: %s", e.what());
            return false;
        }
    }

    bool ready() const override { return ready_; }
    const std::string& name() const override { return name_; }

private:
    void preprocess(const Frame& f) {
        const int sw = f.width;
        const int sh = f.height;
        const float sx = static_cast<float>(sw) / inputW_;
        const float sy = static_cast<float>(sh) / inputH_;
        const size_t plane = static_cast<size_t>(inputW_) * inputH_;

        for (int y = 0; y < inputH_; ++y) {
            const int srcY = std::min(sh - 1, static_cast<int>((y + 0.5f) * sy));
            for (int x = 0; x < inputW_; ++x) {
                const int srcX = std::min(sw - 1, static_cast<int>((x + 0.5f) * sx));
                const uint8_t* p = f.bgra.data() + (static_cast<size_t>(srcY) * sw + srcX) * 4;
                const float b = p[0] / 255.0f;
                const float g = p[1] / 255.0f;
                const float r = p[2] / 255.0f;
                input_[0 * plane + static_cast<size_t>(y) * inputW_ + x] = r;
                input_[1 * plane + static_cast<size_t>(y) * inputW_ + x] = g;
                input_[2 * plane + static_cast<size_t>(y) * inputW_ + x] = b;
            }
        }
    }

    void parseEndToEnd(const float* data, int rows, const Frame& f) {
        const float sx = static_cast<float>(f.width) / inputW_;
        const float sy = static_cast<float>(f.height) / inputH_;
        for (int i = 0; i < rows; ++i) {
            const float* r = data + static_cast<size_t>(i) * 6;
            const float score = r[4];
            if (score < cfg_.conf) continue;
            const int cls = static_cast<int>(std::lround(r[5]));
            if (cls < 0 || cls > 1) continue;
            Detection d;
            d.box = {r[0] * sx, r[1] * sy, (r[2] - r[0]) * sx, (r[3] - r[1]) * sy};
            d.score = score;
            d.cls = cls;
            if (d.box.w > 1 && d.box.h > 1) result_.push_back(d);
        }
    }

    void parseRaw(const float* data, int attrs, int anchors, const Frame& f) {
        const int classes = std::max(1, attrs - 4);
        const float sx = static_cast<float>(f.width) / inputW_;
        const float sy = static_cast<float>(f.height) / inputH_;
        struct Cand {
            Detection d;
        };
        std::vector<Detection> cands;
        cands.reserve(static_cast<size_t>(anchors));

        for (int i = 0; i < anchors; ++i) {
            float best = 0.0f;
            int bestCls = 0;
            for (int c = 0; c < classes; ++c) {
                const float s = data[static_cast<size_t>(4 + c) * anchors + i];
                if (s > best) {
                    best = s;
                    bestCls = c;
                }
            }
            if (best < cfg_.conf) continue;
            const float cx = data[0 * anchors + i];
            const float cy = data[1 * anchors + i];
            const float w = data[2 * anchors + i];
            const float h = data[3 * anchors + i];
            Detection d;
            d.box = {(cx - w * 0.5f) * sx, (cy - h * 0.5f) * sy, w * sx, h * sy};
            d.score = best;
            // Single-class models (person only) are treated as body targets.
            d.cls = (classes == 1) ? 1 : bestCls;
            if (d.box.w > 1 && d.box.h > 1) cands.push_back(d);
        }

        std::sort(cands.begin(), cands.end(), [](const Detection& a, const Detection& b) {
            return a.score > b.score;
        });
        for (const auto& d : cands) {
            bool keep = true;
            for (const auto& k : result_) {
                if (k.cls == d.cls && iou(k.box, d.box) > 0.45f) {
                    keep = false;
                    break;
                }
            }
            if (keep) {
                result_.push_back(d);
                if (result_.size() >= 100) break;
            }
        }
    }

    ModelConfig cfg_;
    std::string name_;
    std::string provider_ = "CPU";
    bool ready_ = false;
    Ort::Env env_{ORT_LOGGING_LEVEL_WARNING, "aiaim"};
    std::unique_ptr<Ort::Session> session_;
    Ort::MemoryInfo memoryInfo_{nullptr};
    std::string inputName_;
    std::vector<std::string> outputNames_;
    std::vector<float> input_;
    int inputW_ = 320;
    int inputH_ = 320;
    std::vector<Detection> result_;
};

std::unique_ptr<Detector> createDetector(const ModelConfig& cfg, std::string& error) {
    auto d = std::make_unique<OnnxDetector>();
    if (!d->load(cfg, error)) return nullptr;
    return d;
}

}  // namespace aiaim
