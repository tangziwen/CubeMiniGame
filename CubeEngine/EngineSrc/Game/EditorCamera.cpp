#include "EditorCamera.h"

#include "EngineSrc/Engine/Engine.h"
#include "EngineSrc/Event/EventMgr.h"
#include "EngineSrc/Scene/SceneMgr.h"
#include "EngineSrc/Scene/ScenePickingSystem.h"

#include <algorithm>
#include <cmath>

namespace tzw {

bool EditorCamera::s_inputBlocked = false;
bool EditorCamera::s_mouseInputBlocked = false;

namespace
{
	constexpr float kMinProjectedLengthSq = 0.000001f;
	constexpr float kMinPitch = -85.0f;
	constexpr float kMaxPitch = 85.0f;
	constexpr float kMinFocusDistance = 2.0f;
	constexpr float kShallowestPitch = -15.0f;
	constexpr float kMouseDegreesPerPixel = 0.25f;
	constexpr float kDragThreshold = 4.0f;
	constexpr float kEdgeWidth = 6.0f;
	constexpr float kDegreeToRadian = 3.14159265359f / 180.0f;

	vec3 projectToXZ(vec3 direction)
	{
		direction.y = 0.0f;
		if (direction.squaredLength() <= kMinProjectedLengthSq)
		{
			return vec3(0.0f, 0.0f, 0.0f);
		}
		direction.normalize();
		return direction;
	}
}

EditorCamera::EditorCamera()
{
	setLocalPriority(-1);
	// Resolve camera drags before editor tools interpret a secondary click.
	setStandaloneEventPriority(101);
}

EditorCamera* EditorCamera::create(Camera* cloneObj)
{
	auto camera = new EditorCamera();
	camera->init(cloneObj);
	return camera;
}

bool EditorCamera::onKeyPress(int keyCode)
{
	if (!isInputBlocked() && g_GetCurrScene()->defaultCamera() == this
		&& keyCode >= TZW_KEY_A && keyCode <= TZW_KEY_Z)
	{
		m_letterKeys.set(keyCode - TZW_KEY_A);
	}
	return false;
}

bool EditorCamera::onKeyRelease(int keyCode)
{
	if (keyCode >= TZW_KEY_A && keyCode <= TZW_KEY_Z)
		m_letterKeys.reset(keyCode - TZW_KEY_A);
	return false;
}

bool EditorCamera::onMousePress(int button, vec2 pos)
{
	if (m_mode != Mode::CityBuilder || isMouseInputBlocked() || g_GetCurrScene()->defaultCamera() != this)
		return false;
	if (m_dragButton >= 0 && m_dragButton != button)
		return true;
	if (button != TZW_MOUSE_BUTTON_RIGHT && button != TZW_MOUSE_BUTTON_MIDDLE)
		return false;
	m_dragButton = button;
	m_dragStarted = false;
	m_oldMousePos = pos;
	return true;
}

bool EditorCamera::onMouseMove(vec2 pos)
{
	if (m_dragButton < 0 || isMouseInputBlocked() || g_GetCurrScene()->defaultCamera() != this)
		return false;
	const vec2 delta = pos - m_oldMousePos;
	if ((delta.x == 0.0f && delta.y == 0.0f) || (!m_dragStarted && delta.length() < kDragThreshold))
		return true;
	m_dragStarted = true;
	m_oldMousePos = pos;
	if (m_dragButton == TZW_MOUSE_BUTTON_RIGHT)
	{
		orbit(delta.x * kMouseDegreesPerPixel, -delta.y * kMouseDegreesPerPixel);
	}
	else
	{
		const float windowHeight = Engine::shared()->windowHeight();
		const float height = windowHeight > 0 ? windowHeight : m_height;
		const float unitsPerPixel = 2.0f * m_cityBuilderFocusDistance * std::tan(m_fov * kDegreeToRadian * 0.5f)
			/ std::max(height, 1.0f);
		const float down = -std::sin(m_pitch * kDegreeToRadian);
		pan((yawRight() * -delta.x + yawForward() * (-delta.y / down)) * unitsPerPixel);
	}
	return true;
}

bool EditorCamera::onMouseRelease(int button, vec2 pos)
{
	if (m_mode != Mode::CityBuilder || g_GetCurrScene()->defaultCamera() != this)
		return false;
	if (button != m_dragButton)
		return button == TZW_MOUSE_BUTTON_RIGHT || button == TZW_MOUSE_BUTTON_MIDDLE;
	onMouseMove(pos);
	const bool isSecondaryClick = button == TZW_MOUSE_BUTTON_RIGHT && !m_dragStarted && !isMouseInputBlocked();
	m_dragButton = -1;
	return !isSecondaryClick;
}

bool EditorCamera::onScroll(vec2 offset)
{
	if (m_mode != Mode::CityBuilder || isMouseInputBlocked()
		|| g_GetCurrScene()->defaultCamera() != this || offset.y == 0.0f)
		return false;
	vec3 target = m_cityBuilderFocus;
	Ray ray;
	if (offset.y > 0.0f && ScenePickingSystem::makeCursorRay(ray))
	{
		if (m_surfaceRaycast)
		{
			vec3 hit;
			if (m_surfaceRaycast(ray, m_far, hit))
				target = hit;
		}
		else if (ray.direction().y < -0.001f)
		{
			const float distance = (target.y - ray.origin().y) / ray.direction().y;
			if (distance > 0 && distance < m_far)
				target = ray.origin() + ray.direction() * distance;
		}
	}
	zoom(offset.y, target);
	return true;
}

void EditorCamera::logicUpdate(float dt)
{
	const bool active = g_GetCurrScene()->defaultCamera() == this;
	if (!active || isInputBlocked())
		m_letterKeys.reset();
	if (!active || isMouseInputBlocked())
		m_dragButton = -1;
	if (!active)
		return;

	auto down = [this](int code) -> int { return m_letterKeys.test(code - TZW_KEY_A); };
	float forward = static_cast<float>(down(TZW_KEY_W) - down(TZW_KEY_S));
	float right = static_cast<float>(down(TZW_KEY_D) - down(TZW_KEY_A));
	const float turn = (down(TZW_KEY_Q) - down(TZW_KEY_E)) * m_rotateSpeed * dt;
	if (m_mode == Mode::CityBuilder)
	{
		const float tilt = (down(TZW_KEY_F) - down(TZW_KEY_R)) * m_rotateSpeed * dt;
		if (turn || tilt)
			orbit(turn, tilt);
		const int zoomDirection = down(TZW_KEY_X) - (down(TZW_KEY_Y) || down(TZW_KEY_Z));
		if (zoomDirection)
			zoom(zoomDirection * 6.0f * dt, m_cityBuilderFocus);
		if (edgeScrolling && !isMouseInputBlocked() && m_dragButton < 0)
		{
			const vec2 mouse = Engine::shared()->getMousePos();
			const vec2 size = Engine::shared()->winSize();
			if (mouse.x >= 0 && mouse.y >= 0 && mouse.x < size.x && mouse.y < size.y)
			{
				right += (mouse.x >= size.x - kEdgeWidth) - (mouse.x < kEdgeWidth);
				forward += (mouse.y < kEdgeWidth) - (mouse.y >= size.y - kEdgeWidth);
			}
		}
	}
	else if (turn)
	{
		m_yaw += turn;
		applyEulerRotation();
	}

	vec3 movement = (m_mode == Mode::CityBuilder ? yawForward() : projectedForward()) * forward
		+ (m_mode == Mode::CityBuilder ? yawRight() : projectedRight()) * right;
	m_isMoving = movement.squaredLength() > kMinProjectedLengthSq;
	if (m_isMoving)
	{
		movement.normalize();
		const vec3 step = movement * (m_moveSpeed * dt);
		if (m_mode == Mode::CityBuilder)
			pan(step * (m_cityBuilderFocusDistance / 10.0f));
		else
			setPos(getPos() + step);
	}
}

void EditorCamera::setRotateQ(const Quaternion& rotateQ)
{
	Node::setRotateQ(rotateQ);
	syncEulerFromRotation();
}

void EditorCamera::setMode(Mode mode)
{
	if (m_mode == mode)
		return;

	m_mode = mode;
	m_letterKeys.reset();
	m_dragButton = -1;
	if (mode == Mode::CityBuilder)
	{
		m_pitch = std::clamp(m_pitch, kMinPitch, kShallowestPitch);
		applyEulerRotation();
		vec3 focus = getPos() + getTransform().forward() * m_cityBuilderFocusDistance;
		if (m_constrainFocus)
			m_constrainFocus(focus);
		setCityBuilderView(focus, m_cityBuilderFocusDistance);
	}
	else
	{
		updateClipPlanes();
	}
}

EditorCamera::Mode EditorCamera::mode() const
{
	return m_mode;
}

void EditorCamera::setCityBuilderView(vec3 focus, float distance)
{
	m_cityBuilderFocus = focus;
	m_cityBuilderFocusDistance = std::clamp(distance, kMinFocusDistance, m_baseFar * 0.8f);
	m_pitch = std::clamp(m_pitch, kMinPitch, kShallowestPitch);
	applyEulerRotation();
	placeOnFocusArm();
}

void EditorCamera::setFocusConstraint(std::function<void(vec3&)> constraint)
{
	m_constrainFocus = std::move(constraint);
}

void EditorCamera::setSurfaceRaycast(std::function<bool(const Ray&, float, vec3&)> raycast)
{
	m_surfaceRaycast = std::move(raycast);
}

void EditorCamera::setMoveSpeed(float speed)
{
	m_moveSpeed = std::max(speed, 0.0f);
}

float EditorCamera::moveSpeed() const
{
	return m_moveSpeed;
}

void EditorCamera::setRotateSpeed(float speed)
{
	m_rotateSpeed = std::max(speed, 0.0f);
}

float EditorCamera::rotateSpeed() const
{
	return m_rotateSpeed;
}

bool EditorCamera::isMoving() const
{
	return m_isMoving;
}

void EditorCamera::setInputBlocked(bool blocked)
{
	s_inputBlocked = blocked;
}

bool EditorCamera::isInputBlocked()
{
	return s_inputBlocked;
}

void EditorCamera::setMouseInputBlocked(bool blocked)
{
	s_mouseInputBlocked = blocked;
}

bool EditorCamera::isMouseInputBlocked()
{
	return s_mouseInputBlocked;
}

void EditorCamera::init(Camera* cloneObj)
{
	setProjection(cloneObj->projection());
	setPos(cloneObj->getPos());
	setRotateQ(cloneObj->getRotateQ());
	setScale(vec3(1.0f, 1.0f, 1.0f));
	cloneObj->getPerspectInfo(&m_fov, &m_aspect, &m_near, &m_far);
	m_baseNear = m_near;
	m_baseFar = m_far;
	m_width = cloneObj->getWidth();
	m_height = cloneObj->getHeight();
	cloneObj->getPixelOffset(m_offsetPixelX, m_offsetPixelY);
	setOffsetPixel(m_offsetPixelX, m_offsetPixelY);
	syncEulerFromRotation();
	EventMgr::shared()->addStandaloneEventListener(this);
}

void EditorCamera::syncEulerFromRotation()
{
	const vec3 forward = getTransform().forward();
	m_pitch = std::clamp(std::asin(std::clamp(forward.y, -1.0f, 1.0f)) / kDegreeToRadian, kMinPitch, kMaxPitch);
	m_yaw = std::atan2(-forward.x, -forward.z) / kDegreeToRadian;
	applyEulerRotation();
}

void EditorCamera::applyEulerRotation()
{
	setRotateE(vec3(m_pitch, m_yaw, 0.0f));
}

void EditorCamera::orbit(float yawDelta, float pitchDelta)
{
	m_yaw = std::remainder(m_yaw + yawDelta, 360.0f);
	m_pitch = std::clamp(m_pitch + pitchDelta, kMinPitch, kShallowestPitch);
	applyEulerRotation();
	placeOnFocusArm();
}

void EditorCamera::zoom(float steps, const vec3& target)
{
	const float oldDistance = m_cityBuilderFocusDistance;
	m_cityBuilderFocusDistance = std::clamp(oldDistance * std::pow(m_zoomSpeed, steps), kMinFocusDistance, m_baseFar * 0.8f);
	const vec3 shift = (target - m_cityBuilderFocus) * (1.0f - m_cityBuilderFocusDistance / oldDistance);
	if (shift.squaredLength() > kMinProjectedLengthSq && m_surfaceRaycast)
	{
		// Move the eye towards the cursor hit, then find the new orbit pivot on the center ray.
		const vec3 forward = getTransform().forward();
		const vec3 eye = m_cityBuilderFocus + shift - forward * m_cityBuilderFocusDistance;
		vec3 pivot;
		if (m_surfaceRaycast(Ray(eye, forward), m_baseFar * 0.8f, pivot))
		{
			setCityBuilderView(pivot, eye.distance(pivot));
			return;
		}
	}
	pan(shift);
}

void EditorCamera::pan(vec3 offset)
{
	m_cityBuilderFocus += offset;
	if (m_constrainFocus)
		m_constrainFocus(m_cityBuilderFocus);
	placeOnFocusArm();
}

void EditorCamera::updateClipPlanes()
{
	// Keep the original draw distance beyond the focus without extending the zoom limit.
	// Pull the near plane out at altitude to retain precision in the D24 depth buffer.
	const float arm = m_mode == Mode::CityBuilder ? m_cityBuilderFocusDistance : 0.f;
	const float nearPlane = std::max(m_baseNear, std::min(0.25f, arm * 0.001f));
	const float farPlane = m_baseFar + arm;
	if (nearPlane == m_near && farPlane == m_far)
		return;
	setPerspective(m_fov, m_aspect, nearPlane, farPlane);
	setOffsetPixel(m_offsetPixelX, m_offsetPixelY);
	setNeedToUpdate(true);
}

void EditorCamera::placeOnFocusArm()
{
	updateClipPlanes();
	setPos(m_cityBuilderFocus - getTransform().forward() * m_cityBuilderFocusDistance);
}

vec3 EditorCamera::projectedForward() const
{
	return projectToXZ(const_cast<EditorCamera*>(this)->getForward());
}

vec3 EditorCamera::projectedRight() const
{
	return projectToXZ(const_cast<EditorCamera*>(this)->getTransform().right());
}

vec3 EditorCamera::yawForward() const
{
	const float yawRad = m_yaw * kDegreeToRadian;
	return vec3(-std::sin(yawRad), 0.0f, -std::cos(yawRad));
}

vec3 EditorCamera::yawRight() const
{
	const float yawRad = m_yaw * kDegreeToRadian;
	return vec3(std::cos(yawRad), 0.0f, -std::sin(yawRad));
}

} // namespace tzw
