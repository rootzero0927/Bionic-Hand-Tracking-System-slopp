// LEARNING POINT 1:
// #include gives your program access to code from libraries.
#include <algorithm>
#include <opencv2/opencv.hpp>
#include "hand_tracker.hpp"
#include <cmath>
#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#include <limits>
// LEARNING POINT 2:
// A namespace groups related code and prevents naming conflicts.

namespace bionic_arm {


// LEARNING POINT 7:
// These pairs describe which landmarks should be connected.
// For example, 0 connects to 1, 1 connects to 2, and so on.

constexpr std::array<std::pair<int, int>, 20>
kHandConnections{{
    {0, 1},
    {1, 2},
    {2, 3},
    {3, 4},

    {0, 5},
    {5, 6},
    {6, 7},
    {7, 8},

    {0, 9},
    {9, 10},
    {10, 11},
    {11, 12},

    {0, 13},
    {13, 14},
    {14, 15},
    {15, 16},

    {0, 17},
    {17, 18},
    {18, 19},
    {19, 20}
}};


// LEARNING POINT 8:
// The AI will eventually return normalized coordinates.
// This function converts them into camera-image pixels.

cv::Point toPixel(
    const cv::Point2f& point,
    const cv::Size& size
) {
    int pixelX = cvRound(
        point.x * static_cast<float>(size.width)
    );

    int pixelY = cvRound(
        point.y * static_cast<float>(size.height)
    );

    return cv::Point(pixelX, pixelY);
}

double calculateJointAngle(
    cv::Point2f A,
    cv::Point2f B,
    cv::Point2f C
) {
    const double bax = static_cast<double>(A.x) - B.x;
    const double bay = static_cast<double>(A.y) - B.y;
    const double bcx = static_cast<double>(C.x) - B.x;
    const double bcy = static_cast<double>(C.y) - B.y;

    const double magnitudeBA = std::hypot(bax, bay);
    const double magnitudeBC = std::hypot(bcx, bcy);

    if (magnitudeBA <= 1e-8 || magnitudeBC <= 1e-8) {
        return std::numeric_limits<double>::quiet_NaN();
    }

    const double dotProduct = bax * bcx + bay * bcy;
    const double denominator = magnitudeBA * magnitudeBC;
    const double cosineTheta = std::clamp(
        dotProduct / denominator,
        -1.0,
        1.0
    );

    return std::acos(cosineTheta)
        * (180.0 / std::acos(-1.0));
}

struct FingerReading {
    const char* name;
    double angleDegrees;
    int servoTarget;
};

int angleToServoTarget(double angleDegrees) {
    if (!std::isfinite(angleDegrees)) {
        return -1;
    }

    // Starter calibration: a straight finger is near 175 degrees and a
    // strongly curled finger is near 60 degrees. Adjust these after testing
    // the direction and safe travel of the real servos.
    constexpr double kOpenFingerAngle = 175.0;
    constexpr double kClosedFingerAngle = 60.0;

    const double clampedAngle = std::clamp(
        angleDegrees,
        kClosedFingerAngle,
        kOpenFingerAngle
    );
    const double curlAmount =
        (kOpenFingerAngle - clampedAngle)
        / (kOpenFingerAngle - kClosedFingerAngle);

    return static_cast<int>(std::lround(curlAmount * 180.0));
}

FingerReading makeFingerReading(
    const char* name,
    const HandObservation& hand,
    LandmarkId first,
    LandmarkId joint,
    LandmarkId third
) {
    const auto& a = hand.landmarks[static_cast<std::size_t>(first)];
    const auto& b = hand.landmarks[static_cast<std::size_t>(joint)];
    const auto& c = hand.landmarks[static_cast<std::size_t>(third)];
    const double angle = calculateJointAngle(a, b, c);

    return FingerReading{name, angle, angleToServoTarget(angle)};
}

std::array<FingerReading, 5> calculateFingerReadings(
    const HandObservation& hand
) {
    return {{
        makeFingerReading(
            "Thumb", hand,
            LandmarkId::ThumbCmc,
            LandmarkId::ThumbMcp,
            LandmarkId::ThumbIp
        ),
        makeFingerReading(
            "Index", hand,
            LandmarkId::IndexMcp,
            LandmarkId::IndexPip,
            LandmarkId::IndexDip
        ),
        makeFingerReading(
            "Middle", hand,
            LandmarkId::MiddleMcp,
            LandmarkId::MiddlePip,
            LandmarkId::MiddleDip
        ),
        makeFingerReading(
            "Ring", hand,
            LandmarkId::RingMcp,
            LandmarkId::RingPip,
            LandmarkId::RingDip
        ),
        makeFingerReading(
            "Pinky", hand,
            LandmarkId::PinkyMcp,
            LandmarkId::PinkyPip,
            LandmarkId::PinkyDip
        )
    }};
}

void drawHands(
    cv::Mat& frame,
    const std::vector<HandObservation>& hands
) {
    for (const auto& hand : hands) {

        for (const auto& connection : kHandConnections) {
            int from = connection.first;
            int to = connection.second;

            cv::Point startingPoint = toPixel(
                hand.landmarks[
                    static_cast<std::size_t>(from)
                ],
                frame.size()
            );

            cv::Point endingPoint = toPixel(
                hand.landmarks[
                    static_cast<std::size_t>(to)
                ],
                frame.size()
            );

            cv::line(
                frame,
                startingPoint,
                endingPoint,
                cv::Scalar(80, 220, 80),
                2,
                cv::LINE_AA
            );
        }

        for (const auto& point : hand.landmarks) {
            cv::circle(
                frame,
                toPixel(point, frame.size()),
                4,
                cv::Scalar(40, 120, 255),
                cv::FILLED,
                cv::LINE_AA
            );
        }
    }
}


// LEARNING POINT 10:
// This reusable function draws readable text.
// OpenCV colors are written in BGR order, not RGB.

void drawText(
    cv::Mat& frame,
    const std::string& text,
    int row,
    const cv::Scalar& color =
        cv::Scalar(235, 235, 235)
) {
    const cv::Point origin(
        16,
        30 + row * 28
    );
    constexpr double fontScale = 0.55;
    constexpr int thickness = 1;
    constexpr int font = cv::FONT_HERSHEY_SIMPLEX;

    // Draw a one-pixel offset outline first, then draw the colored text at
    // the exact same origin, font scale, and thickness. Keeping these values
    // shared prevents the shadow and foreground from drifting out of line.
    cv::putText(
        frame,
        text,
        origin + cv::Point(1, 1),
        font,
        fontScale,
        cv::Scalar(0, 0, 0),
        thickness + 2,
        cv::LINE_AA
    );

    // Draw the colored text.
    cv::putText(
        frame,
        text,
        origin,
        font,
        fontScale,
        color,
        thickness,
        cv::LINE_AA
    );
}


// LEARNING POINT 11:
// argc tells us how many command-line arguments were supplied.
// argv contains those arguments as text.
//
// Running BionicArm.exe 1 would request camera number 1.

std::optional<int> parseCameraIndex(
    int argc,
    char* argv[]
) {
    if (argc <= 1) {
        return 0;
    }

    try {
        std::size_t consumed = 0;

        int index = std::stoi(
            argv[1],
            &consumed
        );

        bool invalidText =
            consumed != std::string(argv[1]).size();

        bool negativeNumber =
            index < 0;

        if (invalidText || negativeNumber) {
            return std::nullopt;
        }

        return index;
    }
    catch (...) {
        return std::nullopt;
    }
}

} // End of namespace bionic_arm


// LEARNING POINT 12:
// Every C++ program begins running inside main().

int main(int argc, char* argv[]) {
    using namespace bionic_arm;


    // Read the requested camera number.

    const auto cameraIndex =
        parseCameraIndex(argc, argv);

    if (!cameraIndex) {
        std::cerr
            << "Usage: BionicArm [camera-index]\n"
            << "Example: BionicArm 0\n";

        return EXIT_FAILURE;
    }


    // Print startup information.

    std::cout
        << "Bionic Arm Vision Starter\n"
        << "OpenCV "
        << CV_VERSION
        << "\n"
        << "Opening camera "
        << *cameraIndex
        << "...\n";


    // LEARNING POINT 13:
    // VideoCapture connects the program to the webcam.

    cv::VideoCapture camera(
        *cameraIndex,
        cv::CAP_ANY
    );

    if (!camera.isOpened()) {
        std::cerr
            << "\nERROR: Could not open camera "
            << *cameraIndex
            << ".\n"
            << "- Close other apps using the webcam.\n"
            << "- Check Windows camera permissions.\n"
            << "- Try another camera index.\n";

        return EXIT_FAILURE;
    }


    // Request a compact 60 FPS camera stream. The camera may choose the
    // closest supported frame rate.

    camera.set(cv::CAP_PROP_FRAME_WIDTH, 640);
camera.set(cv::CAP_PROP_FRAME_HEIGHT, 360);
camera.set(cv::CAP_PROP_FPS, 120);
camera.set(cv::CAP_PROP_BUFFERSIZE, 1);


std::cout << "Requested camera FPS: 120\n"
          << "Actual camera FPS: "
          << camera.get(cv::CAP_PROP_FPS)
          << '\n';


    // LEARNING POINT 14:
    // unique_ptr manages the tracker's memory automatically.
    // This currently creates the placeholder tracker.

    // Resolve models beside the executable so the app works whether it is
    // launched by VS Code, Explorer, or a terminal with another working
    // directory.
    const std::filesystem::path executableDirectory =
        std::filesystem::absolute(argv[0]).parent_path();
    const std::filesystem::path modelDirectory =
        executableDirectory / "models";

    std::unique_ptr<IHandTracker> tracker;
    try {
        tracker = std::make_unique<OpenCvHandTracker>(
            (modelDirectory /
             "palm_detection_mediapipe_2023feb.onnx").string(),
            (modelDirectory /
             "handpose_estimation_mediapipe_2023feb.onnx").string()
        );
    }
    catch (const std::exception& error) {
        std::cerr << "ERROR: Could not initialize hand tracking: "
                  << error.what() << '\n';
        return EXIT_FAILURE;
    }


    // Variables that hold the application's current state.

    bool mirrorImage = true;
    bool showHelp = true;

    double smoothedFps = 0.0;

    auto previousFrameTime =
        std::chrono::steady_clock::now();


    std::cout
        << "Camera opened at "
        << static_cast<int>(
               camera.get(cv::CAP_PROP_FRAME_WIDTH)
           )
        << "x"
        << static_cast<int>(
               camera.get(cv::CAP_PROP_FRAME_HEIGHT)
           )
        << ".\n"
        << "Press Q or Esc to quit.\n"
        << "Press M to mirror.\n"
        << "Press H for help.\n";


    // LEARNING POINT 15:
    // cv::Mat stores an image.
    // Each new webcam image will be placed inside frame.

    cv::Mat frame;
    std::vector<HandObservation> hands;
    std::size_t frameNumber = 0;

    // Neural-network inference is much more expensive than displaying a
    // camera frame. Detect every other frame and reuse the latest landmarks
    // on the frame between detections for a smoother preview.
    constexpr std::size_t kDetectionInterval = 2;


    // LEARNING POINT 16:
    // This is the main camera loop.
    // It repeats once for every webcam frame.

    while (true) {

        bool frameCaptured =
            camera.read(frame);

        if (!frameCaptured || frame.empty()) {
            std::cerr
                << "ERROR: The camera stopped "
                << "returning frames.\n";

            break;
        }


        // Mirror the camera if mirror mode is enabled.

        if (mirrorImage) {
            cv::flip(
                frame,
                frame,
                1
            );
        }


        // LEARNING POINT 17:
        // Ask the tracker to find hands.
        // NullHandTracker currently returns zero hands.

        if (frameNumber % kDetectionInterval == 0) {
            hands = tracker->detect(frame);
        }
        ++frameNumber;


        // Draw any detected landmarks.

        drawHands(
            frame,
            hands
        );

        std::optional<std::array<FingerReading, 5>> fingerReadings;
        if (!hands.empty()) {
            fingerReadings = calculateFingerReadings(hands.front());
        }

        // LEARNING POINT 18:
        // Calculate the number of frames processed per second.

        const auto now =
            std::chrono::steady_clock::now();

        const double seconds =
            std::chrono::duration<double>(
                now - previousFrameTime
            ).count();

        previousFrameTime = now;

        if (seconds > 0.0) {
            const double currentFps =
                1.0 / seconds;

            if (smoothedFps == 0.0) {
                smoothedFps = currentFps;
            }
            else {
                smoothedFps =
                    0.9 * smoothedFps
                    + 0.1 * currentFps;
            }
        }


        // Build the status message.

        std::ostringstream status;

        status
            << "Camera "
            << *cameraIndex
            << " | "
            << std::fixed
            << std::setprecision(1)
            << smoothedFps
            << " FPS | Hands: "
            << hands.size();


        // Draw the status on the camera frame.

        drawText(
            frame,
            status.str(),
            0,
            cv::Scalar(100, 255, 100)
        );


        // Draw the help text if help is enabled.

        if (showHelp) {
            drawText(
                frame,
                tracker->name(),
                1,
                cv::Scalar(80, 210, 255)
            );

            drawText(
                frame,
                "Q/Esc quit   M mirror   H hide help",
                2
            );
        }

        if (fingerReadings) {
            for (std::size_t index = 0;
                 index < fingerReadings->size();
                 ++index) {
                const FingerReading& reading = (*fingerReadings)[index];
                std::ostringstream measurement;
                measurement << reading.name << ": ";

                if (std::isfinite(reading.angleDegrees)) {
                    measurement
                        << std::fixed
                        << std::setprecision(1)
                        << reading.angleDegrees
                        << " deg | servo "
                        << reading.servoTarget;
                }
                else {
                    measurement << "angle unavailable";
                }

                drawText(
                    frame,
                    measurement.str(),
                    3 + static_cast<int>(index),
                    cv::Scalar(255, 220, 80)
                );
            }
        }


        // LEARNING POINT 19:
        // imshow creates the camera window.

        cv::imshow(
            "Bionic Arm - Camera Starter",
            frame
        );


        // LEARNING POINT 20:
        // waitKey pauses for one millisecond and reads the keyboard.

        const int key =
            cv::waitKey(1) & 0xFF;


        // Q or Escape stops the loop.

        if (
            key == 'q'
            || key == 'Q'
            || key == 27
        ) {
            break;
        }


        // M toggles mirror mode.

        if (
            key == 'm'
            || key == 'M'
        ) {
            mirrorImage = !mirrorImage;
        }


        // H toggles the help text.

        if (
            key == 'h'
            || key == 'H'
        ) {
            showHelp = !showHelp;
        }
    }


    // LEARNING POINT 21:
    // Release resources before the program exits.

    camera.release();
    cv::destroyAllWindows();

    return EXIT_SUCCESS;
}
