#pragma once

#include <algorithm>
#include <cmath>

#include <DirectXMath.h>

namespace wb {

// Euler <-> quaternion used by the Fitter's rotation fields. The convention is
// R = Rz(yaw) * Ry(pitch) * Rx(roll) (column-vector math), spelled out here so both
// directions agree exactly and no library convention can drift (-fit-selftest checks it).
namespace fit_math {

struct Mat3 {
	float m[3][3] = {};
};

inline Mat3 MatrixFromQuat(const DirectX::XMFLOAT4& q) {
	const float x = q.x;
	const float y = q.y;
	const float z = q.z;
	const float w = q.w;
	Mat3 r;
	r.m[0][0] = 1.0f - 2.0f * (y * y + z * z);
	r.m[0][1] = 2.0f * (x * y - w * z);
	r.m[0][2] = 2.0f * (x * z + w * y);
	r.m[1][0] = 2.0f * (x * y + w * z);
	r.m[1][1] = 1.0f - 2.0f * (x * x + z * z);
	r.m[1][2] = 2.0f * (y * z - w * x);
	r.m[2][0] = 2.0f * (x * z - w * y);
	r.m[2][1] = 2.0f * (y * z + w * x);
	r.m[2][2] = 1.0f - 2.0f * (x * x + y * y);
	return r;
}

inline DirectX::XMFLOAT4 QuatFromMatrix(const Mat3& r) {
	DirectX::XMFLOAT4 q{0.0f, 0.0f, 0.0f, 1.0f};
	const float trace = r.m[0][0] + r.m[1][1] + r.m[2][2];
	if (trace > 0.0f) {
		const float s = std::sqrt(trace + 1.0f) * 2.0f;
		q.w = 0.25f * s;
		q.x = (r.m[2][1] - r.m[1][2]) / s;
		q.y = (r.m[0][2] - r.m[2][0]) / s;
		q.z = (r.m[1][0] - r.m[0][1]) / s;
	} else if (r.m[0][0] > r.m[1][1] && r.m[0][0] > r.m[2][2]) {
		const float s = std::sqrt(1.0f + r.m[0][0] - r.m[1][1] - r.m[2][2]) * 2.0f;
		q.w = (r.m[2][1] - r.m[1][2]) / s;
		q.x = 0.25f * s;
		q.y = (r.m[0][1] + r.m[1][0]) / s;
		q.z = (r.m[0][2] + r.m[2][0]) / s;
	} else if (r.m[1][1] > r.m[2][2]) {
		const float s = std::sqrt(1.0f + r.m[1][1] - r.m[0][0] - r.m[2][2]) * 2.0f;
		q.w = (r.m[0][2] - r.m[2][0]) / s;
		q.x = (r.m[0][1] + r.m[1][0]) / s;
		q.y = 0.25f * s;
		q.z = (r.m[1][2] + r.m[2][1]) / s;
	} else {
		const float s = std::sqrt(1.0f + r.m[2][2] - r.m[0][0] - r.m[1][1]) * 2.0f;
		q.w = (r.m[1][0] - r.m[0][1]) / s;
		q.x = (r.m[0][2] + r.m[2][0]) / s;
		q.y = (r.m[1][2] + r.m[2][1]) / s;
		q.z = 0.25f * s;
	}
	const float length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
	if (length > 1.0e-8f) {
		q.x /= length;
		q.y /= length;
		q.z /= length;
		q.w /= length;
	}
	return q;
}

} // namespace fit_math

// eulerDeg = (roll about X, pitch about Y, yaw about Z) in degrees.
inline DirectX::XMFLOAT4 QuatFromEulerDeg(const DirectX::XMFLOAT3& eulerDeg) {
	const float roll = DirectX::XMConvertToRadians(eulerDeg.x);
	const float pitch = DirectX::XMConvertToRadians(eulerDeg.y);
	const float yaw = DirectX::XMConvertToRadians(eulerDeg.z);
	const float cr = std::cos(roll);
	const float sr = std::sin(roll);
	const float cp = std::cos(pitch);
	const float sp = std::sin(pitch);
	const float cy = std::cos(yaw);
	const float sy = std::sin(yaw);
	fit_math::Mat3 r;
	r.m[0][0] = cy * cp;
	r.m[0][1] = cy * sp * sr - sy * cr;
	r.m[0][2] = cy * sp * cr + sy * sr;
	r.m[1][0] = sy * cp;
	r.m[1][1] = sy * sp * sr + cy * cr;
	r.m[1][2] = sy * sp * cr - cy * sr;
	r.m[2][0] = -sp;
	r.m[2][1] = cp * sr;
	r.m[2][2] = cp * cr;
	return fit_math::QuatFromMatrix(r);
}

inline DirectX::XMFLOAT3 EulerDegFromQuat(const DirectX::XMFLOAT4& quat) {
	const fit_math::Mat3 r = fit_math::MatrixFromQuat(quat);
	const float sinPitch = std::max(-1.0f, std::min(1.0f, -r.m[2][0]));
	DirectX::XMFLOAT3 out{};
	out.y = DirectX::XMConvertToDegrees(std::asin(sinPitch));
	if (std::abs(sinPitch) > 0.99999f) {
		out.x = 0.0f;
		out.z = DirectX::XMConvertToDegrees(std::atan2(-r.m[0][1], r.m[1][1]));
	} else {
		out.x = DirectX::XMConvertToDegrees(std::atan2(r.m[2][1], r.m[2][2]));
		out.z = DirectX::XMConvertToDegrees(std::atan2(r.m[1][0], r.m[0][0]));
	}
	return out;
}

} // namespace wb
