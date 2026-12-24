#ifndef TZW_EDITORCAMERA_H
#define TZW_EDITORCAMERA_H

#include "EngineSrc/Base/Camera.h"
#include "EngineSrc/Event/Event.h"

#include <bitset>
#include <functional>

namespace tzw {

class Ray;

class EditorCamera : public Camera, public EventListener
{
public:
	enum class Mode
	{
		Free,
		CityBuilder,
	};

	EditorCamera();
	static EditorCamera* create(Camera* cloneObj);

	bool onKeyPress(int keyCode) override;
	bool onKeyRelease(int keyCode) override;
	bool onMouseRelease(int button, vec2 pos) override;
	bool onMousePress(int button, vec2 pos) override;
	bool onMouseMove(vec2 pos) override;
	bool onScroll(vec2 offset) override;
	void logicUpdate(float dt) override;
	void setRotateQ(const Quaternion& rotateQ) override;

	void setMode(Mode mode);
	Mode mode() const;
	void setCityBuilderView(vec3 focus, float distance);
	const vec3& focusPosition() const { return m_cityBuilderFocus; }
	float focusDistance() const { return m_cityBuilderFocusDistance; }
	float fogReferenceDistance() const override { return m_mode == Mode::CityBuilder ? focusDistance() : 0.f; }
	void setFocusConstraint(std::function<void(vec3&)> constraint);
	void setSurfaceRaycast(std::function<bool(const Ray&, float, vec3&)> raycast);
	bool edgeScrolling = false;
	void setMoveSpeed(float speed);
	float moveSpeed() const;
	void setRotateSpeed(float speed);
	float rotateSpeed() const;
	bool isMoving() const;

	static void setInputBlocked(bool blocked);
	static bool isInputBlocked();
	static void setMouseInputBlocked(bool blocked);
	static bool isMouseInputBlocked();

private:
	void init(Camera* cloneObj);
	void syncEulerFromRotation();
	void applyEulerRotation();
	void orbit(float yawDelta, float pitchDelta);
	void zoom(float steps, const vec3& target);
	void pan(vec3 offset);
	void placeOnFocusArm();
	void updateClipPlanes();
	vec3 projectedForward() const;
	vec3 projectedRight() const;
	vec3 yawForward() const;
	vec3 yawRight() const;

	Mode m_mode = Mode::CityBuilder;
	float m_moveSpeed = 10.0f;
	float m_rotateSpeed = 90.0f;
	float m_zoomSpeed = 0.85f;
	std::bitset<26> m_letterKeys;
	bool m_isMoving = false;
	int m_dragButton = -1;
	bool m_dragStarted = false;
	std::function<void(vec3&)> m_constrainFocus;
	std::function<bool(const Ray&, float, vec3&)> m_surfaceRaycast;
	vec2 m_oldMousePos;
	vec3 m_cityBuilderFocus;
	float m_cityBuilderFocusDistance = 10.0f;
	float m_baseNear = 0.f;
	float m_baseFar = 0.f;
	float m_yaw = 0.0f;
	float m_pitch = 0.0f;
	static bool s_inputBlocked;
	static bool s_mouseInputBlocked;
};

} // namespace tzw

#endif // TZW_EDITORCAMERA_H
