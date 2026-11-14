#include "hand_tracker.hpp"

#include <opencv2/dnn.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <limits>
#include <stdexcept>
#include <utility>

namespace bionic_arm {

namespace {

constexpr int kPalmInputSize = 192;
constexpr int kHandInputSize = 224;
constexpr int kPalmBoxValues = 18;
constexpr float kPalmScoreThreshold = 0.55F;
constexpr float kHandScoreThreshold = 0.65F;

float sigmoid(float value) {
    value = std::clamp(value, -80.0F, 80.0F);
    return 1.0F / (1.0F + std::exp(-value));
}

// The palm network predicts offsets from 2,016 fixed anchor centers.
// The first feature map is 24x24 with two anchors per cell.
// The second feature map is 12x12 with six anchors per cell.
std::vector<cv::Point2f> makePalmAnchors() {
    std::vector<cv::Point2f> anchors;
    anchors.reserve(2016);

    const auto addGrid = [&anchors](int gridSize, int anchorsPerCell) {
        for (int y = 0; y < gridSize; ++y) {
            for (int x = 0; x < gridSize; ++x) {
                const cv::Point2f center(
                    (static_cast<float>(x) + 0.5F) / static_cast<float>(gridSize),
                    (static_cast<float>(y) + 0.5F) / static_cast<float>(gridSize));
                for (int repeat = 0; repeat < anchorsPerCell; ++repeat) {
                    anchors.push_back(center);
                }
            }
        }
    };

    addGrid(24, 2);
    addGrid(12, 6);
    return anchors;
}

// These MediaPipe ONNX models use NHWC input instead of OpenCV's usual NCHW.
cv::Mat makeNhwcInput(const cv::Mat& bgrImage, int inputSize) {
    cv::Mat resized;
    cv::resize(bgrImage, resized, cv::Size(inputSize, inputSize), 0.0, 0.0,
               cv::INTER_AREA);
    cv::cvtColor(resized, resized, cv::COLOR_BGR2RGB);
    resized.convertTo(resized, CV_32F, 1.0 / 255.0);

    const int dimensions[] = {1, inputSize, inputSize, 3};
    return cv::Mat(4, dimensions, CV_32F, resized.data).clone();
}

const cv::Mat* findOutputByTotal(
    const std::vector<cv::Mat>& outputs,
    std::size_t total,
    const cv::Mat* skip = nullptr) {
    for (const auto& output : outputs) {
        if (&output != skip && output.total() == total) {
            return &output;
        }
    }
    return nullptr;
}

} // namespace

// LEARNING POINT 1:
// The null tracker is useful when testing only the camera and user interface.
std::vector<HandObservation> NullHandTracker::detect(const cv::Mat&) {
    return {};
}

std::string NullHandTracker::name() const {
    return "Landmark detector not connected yet";
}

// LEARNING POINT 2:
// Impl hides OpenCV's neural-network objects from the public header.
// This design is called the PImpl (pointer to implementation) pattern.
struct OpenCvHandTracker::Impl {
    cv::dnn::Net palmNetwork;
    cv::dnn::Net handPoseNetwork;
    std::string palmModelPath;
    std::string handPoseModelPath;
    std::vector<cv::Point2f> palmAnchors = makePalmAnchors();

    Impl(std::string palmPath, std::string handPosePath)
        : palmModelPath(std::move(palmPath)),
          handPoseModelPath(std::move(handPosePath)) {

        // LEARNING POINT 3:
        // Give a clear error if a model was moved, renamed, or not downloaded.
        if (!std::filesystem::exists(palmModelPath)) {
            throw std::runtime_error(
                "Palm model was not found: " + palmModelPath);
        }

        if (!std::filesystem::exists(handPoseModelPath)) {
            throw std::runtime_error(
                "Hand-pose model was not found: " + handPoseModelPath);
        }

        // LEARNING POINT 4:
        // readNet() reads an ONNX neural network from disk.
        palmNetwork = cv::dnn::readNet(palmModelPath);
        handPoseNetwork = cv::dnn::readNet(handPoseModelPath);

        if (palmNetwork.empty()) {
            throw std::runtime_error(
                "OpenCV could not load the palm model: " + palmModelPath);
        }

        if (handPoseNetwork.empty()) {
            throw std::runtime_error(
                "OpenCV could not load the hand-pose model: " + handPoseModelPath);
        }

        // LEARNING POINT 5:
        // Start on the CPU. A GPU can be added later without changing main.cpp.
        palmNetwork.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
        palmNetwork.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
        handPoseNetwork.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
        handPoseNetwork.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
    }
};

OpenCvHandTracker::OpenCvHandTracker(
    const std::string& palmModelPath,
    const std::string& handPoseModelPath)
    : impl_(std::make_unique<Impl>(palmModelPath, handPoseModelPath)) {}

OpenCvHandTracker::~OpenCvHandTracker() = default;

// LEARNING POINT 6:
// This checkpoint loads and validates both networks. The next section will:
// 1. Resize a camera frame for the palm network.
// 2. Decode its output into a palm rectangle.
// 3. Crop and rotate the hand.
// 4. Run the hand-pose network and return its 21 points.
std::vector<HandObservation> OpenCvHandTracker::detect(const cv::Mat& bgrFrame) {
    if (bgrFrame.empty()) {
        return {};
    }

    // STEP 1: Letterbox the camera image into the palm model's square input.
    const float resizeScale = std::min(
        static_cast<float>(kPalmInputSize) / static_cast<float>(bgrFrame.cols),
        static_cast<float>(kPalmInputSize) / static_cast<float>(bgrFrame.rows));
    const int resizedWidth = std::max(1, cvRound(bgrFrame.cols * resizeScale));
    const int resizedHeight = std::max(1, cvRound(bgrFrame.rows * resizeScale));
    const int padLeft = (kPalmInputSize - resizedWidth) / 2;
    const int padTop = (kPalmInputSize - resizedHeight) / 2;

    cv::Mat resizedFrame;
    cv::resize(bgrFrame, resizedFrame, cv::Size(resizedWidth, resizedHeight));
    cv::Mat palmImage;
    cv::copyMakeBorder(
        resizedFrame,
        palmImage,
        padTop,
        kPalmInputSize - resizedHeight - padTop,
        padLeft,
        kPalmInputSize - resizedWidth - padLeft,
        cv::BORDER_CONSTANT,
        cv::Scalar());

    impl_->palmNetwork.setInput(makeNhwcInput(palmImage, kPalmInputSize));
    std::vector<cv::Mat> palmOutputs;
    impl_->palmNetwork.forward(
        palmOutputs, impl_->palmNetwork.getUnconnectedOutLayersNames());

    const cv::Mat* palmBoxes = findOutputByTotal(
        palmOutputs, impl_->palmAnchors.size() * kPalmBoxValues);
    const cv::Mat* palmScores = findOutputByTotal(
        palmOutputs, impl_->palmAnchors.size());

    if (palmBoxes == nullptr || palmScores == nullptr) {
        throw std::runtime_error(
            "The palm model returned unexpected output shapes.");
    }

    const float* boxData = palmBoxes->ptr<float>();
    const float* scoreData = palmScores->ptr<float>();
    int bestPalm = -1;
    float bestPalmScore = kPalmScoreThreshold;

    for (std::size_t index = 0; index < impl_->palmAnchors.size(); ++index) {
        const float score = sigmoid(scoreData[index]);
        if (score > bestPalmScore) {
            bestPalmScore = score;
            bestPalm = static_cast<int>(index);
        }
    }

    if (bestPalm < 0) {
        return {};
    }

    // STEP 2: Decode the strongest palm box from its anchor.
    const float* palm = boxData + bestPalm * kPalmBoxValues;
    const cv::Point2f anchor = impl_->palmAnchors[bestPalm];
    const float palmCenterX =
        (anchor.x + palm[0] / kPalmInputSize) * kPalmInputSize;
    const float palmCenterY =
        (anchor.y + palm[1] / kPalmInputSize) * kPalmInputSize;
    const float palmWidth = std::abs(palm[2]);
    const float palmHeight = std::abs(palm[3]);

    const auto toOriginal = [&](float x, float y) {
        return cv::Point2f(
            (x - static_cast<float>(padLeft)) / resizeScale,
            (y - static_cast<float>(padTop)) / resizeScale);
    };

    const cv::Point2f palmCenter = toOriginal(palmCenterX, palmCenterY);
    const float decodedPalmWidth = palmWidth / resizeScale;
    const float decodedPalmHeight = palmHeight / resizeScale;

    // STEP 3: Create a generous square crop around the palm. The upward shift
    // includes the fingers, which extend above the palm in a typical pose.
    const float cropSize = std::clamp(
        std::max(decodedPalmWidth, decodedPalmHeight) * 3.5F,
        64.0F,
        static_cast<float>(std::max(bgrFrame.cols, bgrFrame.rows)) * 1.5F);
    const cv::Point2f cropCenter(
        palmCenter.x,
        palmCenter.y - decodedPalmHeight * 0.45F);
    const int patchSize = std::max(2, cvRound(cropSize));

    cv::Mat handCrop;
    cv::getRectSubPix(
        bgrFrame, cv::Size(patchSize, patchSize), cropCenter, handCrop,
        CV_8UC3);
    if (handCrop.empty()) {
        return {};
    }

    // STEP 4: Run the 21-landmark hand-pose network.
    impl_->handPoseNetwork.setInput(makeNhwcInput(handCrop, kHandInputSize));
    std::vector<cv::Mat> handOutputs;
    impl_->handPoseNetwork.forward(
        handOutputs, impl_->handPoseNetwork.getUnconnectedOutLayersNames());

    const cv::Mat* screenLandmarks = nullptr;
    std::vector<const cv::Mat*> scalarOutputs;
    for (const auto& output : handOutputs) {
        if (output.total() == 63 && screenLandmarks == nullptr) {
            screenLandmarks = &output;
        } else if (output.total() == 1) {
            scalarOutputs.push_back(&output);
        }
    }

    if (screenLandmarks == nullptr || scalarOutputs.size() < 2) {
        throw std::runtime_error(
            "The hand-pose model returned unexpected output shapes.");
    }

    // For this model the first scalar is confidence and the second is
    // handedness. Confidence is already in the range 0..1.
    float handConfidence = scalarOutputs[0]->ptr<float>()[0];
    float handedness = scalarOutputs[1]->ptr<float>()[0];
    if (handConfidence < kHandScoreThreshold) {
        // Some OpenCV versions expose the two scalar outputs in reverse order.
        if (handedness >= kHandScoreThreshold) {
            std::swap(handConfidence, handedness);
        } else {
            return {};
        }
    }

    HandObservation observation;
    observation.confidence = handConfidence;
    observation.isLeftHand = handedness < 0.5F;

    const float cropLeft = cropCenter.x - cropSize * 0.5F;
    const float cropTop = cropCenter.y - cropSize * 0.5F;
    const float* landmarkData = screenLandmarks->ptr<float>();
    for (std::size_t index = 0; index < observation.landmarks.size(); ++index) {
        const float x = cropLeft +
            (landmarkData[index * 3] / kHandInputSize) * cropSize;
        const float y = cropTop +
            (landmarkData[index * 3 + 1] / kHandInputSize) * cropSize;

        observation.landmarks[index] = cv::Point2f(
            std::clamp(x / static_cast<float>(bgrFrame.cols), 0.0F, 1.0F),
            std::clamp(y / static_cast<float>(bgrFrame.rows), 0.0F, 1.0F));
    }

    return {observation};
}

std::string OpenCvHandTracker::name() const {
    return "OpenCV palm + 21-point hand tracker";
}

} // namespace bionic_arm
