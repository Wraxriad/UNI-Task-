#include "MainWindow.h"
#include "Logger.h"
#include "ui_MainWindow.h"
#include "Renderer.h"
#include "BallPhysics.h"
#include <QKeyEvent>
#include <QColorDialog>

MainWindow::MainWindow(QWidget *parent) :
    QMainWindow(parent),
    ui(new Ui::MainWindow),
    mLogger(Logger::getInstance())
{
    qDebug() << "=== MainWindow constructor started ===";

    ui->setupUi(this);
    qDebug() << "UI setup complete";

    mLogger.setMainWindow(this);
    qDebug() << "Logger set";

    resize(1300, 850);
    setWindowTitle("Vulkan 26");
    qDebug() << "Window sized";

    mVulkanWindow = new Renderer();
    qDebug() << "Renderer created";

    mVulkanWindow->setTitle("Renderer");
    mVulkanWindow->setMainWindow(this);
    qDebug() << "MainWindow set on renderer";

    mVulkanWindow->setWidth(1000);
    mVulkanWindow->setHeight(800);
    qDebug() << "About to call initVulkan()";

    mVulkanWindow->initVulkan();
    qDebug() << "initVulkan() completed";

    QWidget* vulkanWidget = QWidget::createWindowContainer(mVulkanWindow, this);
    vulkanWidget->setMinimumSize(1000, 600);
    vulkanWidget->setFocusPolicy(Qt::StrongFocus);
    vulkanWidget->setFocus();
    ui->VulkanLayout->addWidget(vulkanWidget);
    qDebug() << "Vulkan widget added";

    mCamera = mVulkanWindow->getCamera();
    qDebug() << "Camera obtained";

    // === SPAWN OBJECTS HERE ===
    spawnTestObjects();
    qDebug() << "Objects spawned";

    statusBar()->showMessage(" Everybody loves Vulkan! ");

    mUpdateTimer = new QTimer(this);
    connect(mUpdateTimer, &QTimer::timeout, this, &MainWindow::updateFrame);
    mUpdateTimer->start(16);

    qDebug() << "=== MainWindow constructor finished ===";
}

void MainWindow::updateFrame()
{
    handleInput();

    const float dt = 0.016f;

    if (mBallObject && mTerrainObject) {
        //PLAYER BALL INPUT FORCE ===
        glm::vec3 pushDir(0.0f);
        glm::vec3 camForward = glm::normalize(glm::vec3(mCamera->mForward.x, 0.0f, mCamera->mForward.z));
        glm::vec3 camRight   = glm::normalize(glm::vec3(mCamera->mRight.x, 0.0f, mCamera->mRight.z));

        if (mInput.Up)    pushDir += camForward;
        if (mInput.Down)  pushDir -= camForward;
        if (mInput.Right) pushDir += camRight;
        if (mInput.Left)  pushDir -= camRight;

        if (glm::length(pushDir) > 0.0f) {
            pushDir = glm::normalize(pushDir);
            float pushForce = 15.0f;
            mBallPhysics.inputForce = pushDir * pushForce;
        } else {
            mBallPhysics.inputForce = glm::vec3(0.0f);
        }

        // CHASER BALL AI ===
        if (mChaserBallObject) {
            glm::vec3 toTarget = mBallPhysics.position - mChaserBallPhysics.position;
            toTarget.y = 0.0f;

            float distToTarget = glm::length(toTarget);
            if (distToTarget > 1e-4f) {
                glm::vec3 chaseDir = glm::normalize(toTarget);
                float chaseForce = 13.5f;
                mChaserBallPhysics.inputForce = chaseDir * chaseForce;
            } else {
                mChaserBallPhysics.inputForce = glm::vec3(0.0f);
            }
        }

        Mesh* mesh = mTerrainObject->getMesh();
        const auto& vertices = mesh->getVertices();
        const auto& indices  = mesh->getIndices();
        glm::mat4 terrainModel = mTerrainObject->getModelMatrix();

        //UPDATE PHYSICS ===
        mBallPhysics.update(dt, vertices, indices, terrainModel);

        if (mChaserBallObject) {
            mChaserBallPhysics.update(dt, vertices, indices, terrainModel);
            BallPhysics::resolveCollision(mBallPhysics, mChaserBallPhysics, 0.75f);
            mChaserBallObject->setPosition(mChaserBallPhysics.position);
        }

        mBallObject->setPosition(mBallPhysics.position);

        // RUG DEFORMATION & VISUAL TRACE ===
        applyRugDeformationAndTrace();
    }

    mVulkanWindow->requestUpdate();
}

MainWindow::~MainWindow()
{
    if (mUpdateTimer) {
        mUpdateTimer->stop();
        delete mUpdateTimer;
    }

    if(mVulkanWindow)
    {
        delete mVulkanWindow;
        mVulkanWindow = nullptr;
    }
    delete ui;
}

void MainWindow::start()
{
    LOGW("Start is called");
    // This starts the update and rendering in the VulkanWindow
    mVulkanWindow->requestUpdate();
}

void MainWindow::spawnTestObjects()
{
    mTerrainObject = mVulkanWindow->spawnBSplineTerrain("Castle_2_Points.txt", 30);
    if (mTerrainObject) {
        mTerrainObject->setPosition(glm::vec3(0.0f, -10.0f, 0.0f));
        mTerrainObject->setScale(glm::vec3(1.0f, 1.0f, 0.3f));
        mTerrainObject->setRotation(glm::vec3(0.0f, 0.0f, 0.0f));
    }

    float ballVisualScale = 5.0f;

    mBallObject = mVulkanWindow->spawnObject("ball.obj", "", glm::vec3(0.0f), glm::vec3(ballVisualScale));

    mChaserBallObject = mVulkanWindow->spawnObject("ball.obj", "", glm::vec3(0.0f), glm::vec3(ballVisualScale));
    if (mChaserBallObject && mChaserBallObject->getMaterial()) {
        mChaserBallObject->getMaterial()->color = glm::vec4(1.0f, 0.25f, 0.15f, 1.0f);
    }

    float maxVertexRadius = 0.0f;
    if (mBallObject && mBallObject->getMesh() && !mBallObject->getMesh()->getVertices().empty()) {
        for (const auto& v : mBallObject->getMesh()->getVertices()) {
            maxVertexRadius = std::max(maxVertexRadius, std::abs(v.position.y));
        }
    }

    float calculatedRadius = (maxVertexRadius > 1e-4f) ? (maxVertexRadius * ballVisualScale) : 0.3f;
    mBallPhysics.radius = calculatedRadius;
    mChaserBallPhysics.radius = calculatedRadius;

    if (mTerrainObject && !mTerrainObject->getMesh()->getIndices().empty()) {
        const auto& indices = mTerrainObject->getMesh()->getIndices();
        const auto& verts = mTerrainObject->getMesh()->getVertices();
        glm::mat4 modelMat = mTerrainObject->getModelMatrix();

        glm::vec2 minXZ(1e9f);
        glm::vec2 maxXZ(-1e9f);

        for (const auto& v : verts) {
            glm::vec3 worldPos = glm::vec3(modelMat * glm::vec4(v.position, 1.0f));
            minXZ.x = std::min(minXZ.x, worldPos.x);
            minXZ.y = std::min(minXZ.y, worldPos.z);
            maxXZ.x = std::max(maxXZ.x, worldPos.x);
            maxXZ.y = std::max(maxXZ.y, worldPos.z);
        }

        glm::vec2 mapCenterXZ = (minXZ + maxXZ) * 0.5f;

        float minDistanceSq = std::numeric_limits<float>::max();
        glm::vec3 bestBallPos(0.0f);
        int bestTriIndex = -1;

        for (size_t i = 0; i < indices.size(); i += 3) {
            glm::vec3 a = glm::vec3(modelMat * glm::vec4(verts[indices[i + 0]].position, 1.0f));
            glm::vec3 b = glm::vec3(modelMat * glm::vec4(verts[indices[i + 1]].position, 1.0f));
            glm::vec3 c = glm::vec3(modelMat * glm::vec4(verts[indices[i + 2]].position, 1.0f));

            glm::vec3 triCenter = (a + b + c) / 3.0f;
            glm::vec2 triCenterXZ(triCenter.x, triCenter.z);

            float distSq = glm::dot(mapCenterXZ - triCenterXZ, mapCenterXZ - triCenterXZ);
            if (distSq < minDistanceSq) {
                minDistanceSq = distSq;
                bestTriIndex = static_cast<int>(i / 3);
                bestBallPos = triCenter + glm::vec3(0.0f, mBallPhysics.radius, 0.0f);
            }
        }

        if (bestTriIndex != -1) {
            mBallPhysics.position = bestBallPos;
            mBallPhysics.velocity = glm::vec3(0.0f);
            mBallPhysics.acceleration = glm::vec3(0.0f);
            mBallPhysics.currentTriangleIndex = bestTriIndex;
            mBallPhysics.isAirborne = false;
            mBallObject->setPosition(mBallPhysics.position);

            mChaserBallPhysics.position = bestBallPos + glm::vec3(3.0f, 0.0f, 2.0f);
            mChaserBallPhysics.velocity = glm::vec3(0.0f);
            mChaserBallPhysics.acceleration = glm::vec3(0.0f);
            mChaserBallPhysics.isAirborne = true;
            mChaserBallPhysics.currentTriangleIndex = -1;
            if (mChaserBallObject) {
                mChaserBallObject->setPosition(mChaserBallPhysics.position);
            }
        }
    }
}

void MainWindow::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        quitApp();
    }
    if (event->key() == Qt::Key_Space) {
        start();
    }
    if (event->key() == Qt::Key_W) mInput.W = true;
    if (event->key() == Qt::Key_S) mInput.S = true;
    if (event->key() == Qt::Key_A) mInput.A = true;
    if (event->key() == Qt::Key_D) mInput.D = true;

    // === Arrow keys pressed ===
    if (event->key() == Qt::Key_Up)    mInput.Up = true;
    if (event->key() == Qt::Key_Down)  mInput.Down = true;
    if (event->key() == Qt::Key_Left)  mInput.Left = true;
    if (event->key() == Qt::Key_Right) mInput.Right = true;
}

void MainWindow::keyReleaseEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_W) mInput.W = false;
    if (event->key() == Qt::Key_S) mInput.S = false;
    if (event->key() == Qt::Key_A) mInput.A = false;
    if (event->key() == Qt::Key_D) mInput.D = false;

    // === Arrow keys released ===
    if (event->key() == Qt::Key_Up)    mInput.Up = false;
    if (event->key() == Qt::Key_Down)  mInput.Down = false;
    if (event->key() == Qt::Key_Left)  mInput.Left = false;
    if (event->key() == Qt::Key_Right) mInput.Right = false;
}

glm::vec3 MainWindow::getMouseRay(int mouseX, int mouseY)
{
    float width  = static_cast<float>(mVulkanWindow->width());
    float height = static_cast<float>(mVulkanWindow->height());


    float x = (2.0f * mouseX) / width - 1.0f;
    float y = (2.0f * mouseY) / height - 1.0f;

    glm::mat4 view = mCamera->getViewMatrix();
    glm::mat4 proj = glm::perspective(glm::radians(45.0f), width / height, 0.2f, 2000.0f);
    proj[1][1] *= -1;

    glm::mat4 invVP = glm::inverse(proj * view);


    glm::vec4 nearPoint = invVP * glm::vec4(x, y, 0.0f, 1.0f);
    nearPoint /= nearPoint.w;

    glm::vec4 farPoint = invVP * glm::vec4(x, y, 1.0f, 1.0f);
    farPoint /= farPoint.w;

    return glm::normalize(glm::vec3(farPoint - nearPoint));
}

bool MainWindow::rayIntersectsSphere(const glm::vec3& rayOrigin, const glm::vec3& rayDir,
                                     const glm::vec3& sphereCenter, float radius)
{
    glm::vec3 oc = rayOrigin - sphereCenter;
    float b = glm::dot(oc, rayDir);
    float c = glm::dot(oc, oc) - radius * radius;
    float discriminant = b * b - c;
    if (discriminant < 0.0f) return false;

    float sqrtDisc = std::sqrt(discriminant);
    float t1 = -b - sqrtDisc;
    float t2 = -b + sqrtDisc;
    return (t1 > 0.0f || t2 > 0.0f);
}

void MainWindow::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && mBallObject) {
        glm::vec3 rayOrigin = mCamera->getPosition();
        glm::vec3 rayDir = getMouseRay(event->pos().x(), event->pos().y());

        float clickRadius = std::max(mBallPhysics.radius * 1.5f, 0.6f);

        if (rayIntersectsSphere(rayOrigin, rayDir, mBallPhysics.position, clickRadius)) {
            mIsDraggingBall = true;
            mBallPhysics.isGrabbed = true;
            mBallPhysics.isAirborne = true;
            mBallPhysics.currentTriangleIndex = -1;

            mDragPlaneNormal = -mCamera->mForward;
            mDragPlanePoint  = mBallPhysics.position;

            float denom = glm::dot(rayDir, mDragPlaneNormal);
            if (std::abs(denom) > 1e-5f) {
                float t = glm::dot(mDragPlanePoint - rayOrigin, mDragPlaneNormal) / denom;
                glm::vec3 hitPoint = rayOrigin + rayDir * t;
                mDragOffset = mBallPhysics.position - hitPoint;
            } else {
                mDragOffset = glm::vec3(0.0f);
            }

            mLastDragPos = mBallPhysics.position;
            LOGH("Grabbed Ball!");
            return;
        }
    }

    if (event->button() == Qt::RightButton) {
        mInput.RMB = true;
        mMouseXlast = event->pos().x();
        mMouseYlast = event->pos().y();
    }
}

void MainWindow::mouseMoveEvent(QMouseEvent *event)
{
    if (mIsDraggingBall && mBallObject) {
        glm::vec3 rayOrigin = mCamera->getPosition();
        glm::vec3 rayDir = getMouseRay(event->pos().x(), event->pos().y());

        float denom = glm::dot(rayDir, mDragPlaneNormal);
        if (std::abs(denom) > 1e-5f) {
            float t = glm::dot(mDragPlanePoint - rayOrigin, mDragPlaneNormal) / denom;
            if (t > 0.0f) {
                glm::vec3 hitPoint = rayOrigin + rayDir * t + mDragOffset;
                mLastDragPos = mBallPhysics.position;
                mBallPhysics.position = hitPoint;
                mBallObject->setPosition(hitPoint);
            }
        }
        return;
    }

    if (mInput.RMB) {
        int deltaX = event->pos().x() - mMouseXlast;
        int deltaY = event->pos().y() - mMouseYlast;

        mCamera->mYaw   -= deltaX * mCameraRotationSpeed;
        mCamera->mPitch -= deltaY * mCameraRotationSpeed;

        if (mCamera->mPitch > 89.0f)  mCamera->mPitch = 89.0f;
        if (mCamera->mPitch < -89.0f) mCamera->mPitch = -89.0f;
    }

    mMouseXlast = event->pos().x();
    mMouseYlast = event->pos().y();
}

void MainWindow::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && mIsDraggingBall) {
        mIsDraggingBall = false;
        mBallPhysics.isGrabbed = false;
        mBallPhysics.isAirborne = true;
        mBallPhysics.currentTriangleIndex = -1;


        glm::vec3 throwVel = (mBallPhysics.position - mLastDragPos) / 0.016f;
        if (glm::length(throwVel) > 25.0f) {
            throwVel = glm::normalize(throwVel) * 25.0f;
        }
        mBallPhysics.velocity = throwVel;

        LOGH("Dropped Ball!");
    }

    if (event->button() == Qt::RightButton) mInput.RMB = false;
}

void MainWindow::wheelEvent(QWheelEvent *event)
{
    QPoint numDegrees = event->angleDelta() / 8;

    if (mIsDraggingBall) {
        float step = (numDegrees.y() > 0) ? 1.5f : -1.5f;
        glm::vec3 forward = glm::normalize(mCamera->mForward);
        mDragPlanePoint += forward * step;
        mBallPhysics.position += forward * step;
        mBallObject->setPosition(mBallPhysics.position);
        event->accept();
        return;
    }

    if (mInput.RMB) {
        float speedStep = mDefaultCameraSpeed * 0.3f;
        if (numDegrees.y() > 0) {
            mCameraSpeed += speedStep;
            if (mCameraSpeed > (mDefaultCameraSpeed * 20.0f))
                mCameraSpeed = mDefaultCameraSpeed * 20.0f;
        } else if (numDegrees.y() < 0) {
            mCameraSpeed -= speedStep;
            if (mCameraSpeed < (mDefaultCameraSpeed * 0.1f))
                mCameraSpeed = mDefaultCameraSpeed * 0.1f;
        }
    }
    event->accept();
}


void MainWindow::handleInput() {
    if (!mCamera) {
        LOGE("Camera is null!");
        return;
    }

    static int frameCount = 0;
    frameCount++;

    if (mInput.W || mInput.S || mInput.A || mInput.D || mInput.RMB) {
        if (frameCount % 30 == 0) {
            LOGH(QString("Input state - W:%1 S:%2 A:%3 D:%4 RMB:%5")
                     .arg(mInput.W)
                     .arg(mInput.S)
                     .arg(mInput.A)
                     .arg(mInput.D)
                     .arg(mInput.RMB)
                     .toStdString());
        }
    }

    mCamera->resetCamera();

    bool isMoving = false;

    if (mInput.RMB) {
        if (frameCount % 30 == 0) {
            LOGH("RMB is pressed - movement enabled");
        }

        if (mInput.W) {
            mCamera->mCameraMovement.z += mCameraSpeed;
            isMoving = true;
        }
        if (mInput.S) {
            mCamera->mCameraMovement.z -= mCameraSpeed;
            isMoving = true;
        }
        if (mInput.D) {
            mCamera->mCameraMovement.x += mCameraSpeed;
            isMoving = true;
        }
        if (mInput.A) {
            mCamera->mCameraMovement.x -= mCameraSpeed;
            isMoving = true;
        }
    } else {
        // If keys are pressed but RMB isn't held, show warning occasionally
        if ((mInput.W || mInput.S || mInput.A || mInput.D) && frameCount % 30 == 0) {
            LOGW("Keys pressed but RMB not held - movement disabled");
        }
    }

    // Log movement values before update
    if (isMoving && frameCount % 30 == 0) {
        LOGH(QString("CameraMovement before update: (%1, %2, %3)")
                 .arg(mCamera->mCameraMovement.x)
                 .arg(mCamera->mCameraMovement.y)
                 .arg(mCamera->mCameraMovement.z)
                 .toStdString());
    }

    mCamera->updateCamera();

    // Log new position after update
    if (isMoving && frameCount % 30 == 0) {
        LOGH(QString("New Camera Position: (%1, %2, %3)")
                 .arg(mCamera->mPosition.x, 0, 'f', 2)
                 .arg(mCamera->mPosition.y, 0, 'f', 2)
                 .arg(mCamera->mPosition.z, 0, 'f', 2)
                 .toStdString());
    }

    // Update status bar (keep your existing code)
    float multiplier = mCameraSpeed / mDefaultCameraSpeed;
    statusBar()->showMessage(QString("Camera position ") +
                             "x: " + QString::number(double(mCamera->mPosition.x), 'f', 2) + ", " +
                             "y: " + QString::number(double(mCamera->mPosition.y), 'f', 2) + ", " +
                             "z: " + QString::number(double(mCamera->mPosition.z), 'f', 2) + "     " +
                             "Camera speed: " + QString::number(double(multiplier), 'f', 1) + "x");
}
void MainWindow::on_action_BackgroundColor_triggered()
{
    // Here you should get the current color from the Renderer class
    QColor currentColor = QColor::fromRgbF(1.0, 0.0, 0.0); // Red as default for now

    //QColor has a strange format, so have to fix the string a bit for logging
    QString colorString = QString("currentColor: %1").arg(currentColor.name());
    LOGH(colorString.toStdString());

    // Open color dialog - with currentColor selected
    QColor color = QColorDialog::getColor(currentColor, this, "Choose Color");
    colorString = QString("new Color: %1").arg(color.name());
    LOGW(colorString.toStdString());

    //Now you can push this color to the Renderer, to use this as the VkClearValue clearColor!
}

void MainWindow::on_action_Quit_triggered()
{
    quitApp();
}

void MainWindow::quitApp()
{
    delete mVulkanWindow;
    mVulkanWindow = nullptr;
    close(); // calls Qt to close the app
}

void MainWindow::on_actionLog_to_Console_toggled(bool arg)
{
    mLogger.setPrintToConsole( arg );
}

void MainWindow::on_actionDelete_Logfile_at_start_toggled(bool arg)
{
    mLogger.setDeleteLogFileAtStart( arg );
}

void MainWindow::on_actionLog_to_File_toggled(bool arg)
{
    mLogger.setLogToFile( arg );
}

void MainWindow::applyRugDeformationAndTrace()
{
    if (!mTerrainObject || !mTerrainObject->getMesh()) return;

    Mesh* mesh = mTerrainObject->getMesh();
    auto& verts = mesh->getVertices();
    if (verts.empty()) return;

    if (!mTerrainBaseSaved || mOriginalTerrainY.size() != verts.size()) {
        mOriginalTerrainY.resize(verts.size());
        mOriginalTerrainColors.resize(verts.size());
        mTrailDepression.assign(verts.size(), 0.0f);

        for (size_t i = 0; i < verts.size(); ++i) {
            mOriginalTerrainY[i] = verts[i].position.y;
            mOriginalTerrainColors[i] = verts[i].color;
        }
        mTerrainBaseSaved = true;
    }

    glm::mat4 invModel = glm::inverse(mTerrainObject->getModelMatrix());
    glm::vec3 localBallPos = glm::vec3(invModel * glm::vec4(mBallPhysics.position, 1.0f));

    float rugRadius = mBallPhysics.radius * 2.2f;
    float maxSinkDepth = mBallPhysics.radius * 0.45f;
    float permanentTrackDepth = mBallPhysics.radius * 0.18f;

    bool meshChanged = false;

        if (!mBallPhysics.isAirborne) {
        for (size_t i = 0; i < verts.size(); ++i) {
            float dx = verts[i].position.x - localBallPos.x;
            float dz = verts[i].position.z - localBallPos.z;
            float distSq = dx * dx + dz * dz;

            if (distSq < rugRadius * rugRadius) {
                float dist = std::sqrt(distSq);
                float normDist = dist / rugRadius;

                if (normDist < 0.6f) {
                    float stampStrength = (1.0f - normDist / 0.6f) * 0.05f;
                    mTrailDepression[i] = std::min(mTrailDepression[i] + stampStrength, permanentTrackDepth);

                    glm::vec3 trackColor = glm::vec3(0.08f, 0.06f, 0.04f);
                    verts[i].color = glm::mix(verts[i].color, trackColor, 0.12f);
                    meshChanged = true;
                }

                float elasticOffset = 0.0f;
                if (normDist < 0.8f) {
                    float t = normDist / 0.8f;
                    elasticOffset = -maxSinkDepth * 0.5f * (1.0f + std::cos(glm::pi<float>() * t));
                } else {
                    float t = (normDist - 0.8f) / 0.2f;
                    elasticOffset = (maxSinkDepth * 0.12f) * std::sin(glm::pi<float>() * t);
                }

                verts[i].position.y = mOriginalTerrainY[i] - mTrailDepression[i] + elasticOffset;
                meshChanged = true;
            } else if (verts[i].position.y != (mOriginalTerrainY[i] - mTrailDepression[i])) {
                verts[i].position.y = mOriginalTerrainY[i] - mTrailDepression[i];
                meshChanged = true;
            }
        }
    }

    if (meshChanged && (++mMeshUpdateCounter % 2 == 0)) {
        mVulkanWindow->updateMeshVertexBuffer(mesh);
    }
}

