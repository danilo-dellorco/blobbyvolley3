/*=============================================================================
Blobby Volley 3 - deterministic trigonometry for the simulation (Blobby Volley Enhanced)

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
=============================================================================*/

#pragma once

#include <cmath>

/*! \brief sin, cos and atan2 made of + - * / and sqrt only.

	A LAN match runs the same simulation on two phones in lockstep (only the
	inputs travel), so every step must give the same bits on both. + - * /
	and sqrt are exact IEEE operations; the sin / cos / atan2 of the C library
	are not: each Android version may bring its own, and a last bit that
	differs once would split the two matches apart. These run in double and
	are rounded to float at the end: the results are those of the library in
	practice (errors far below a float's last bit), but the same everywhere.
	Used by DuelMatch and PhysicWorld (the simulation), not by the drawing.
*/
namespace det
{
	constexpr double PI = 3.14159265358979323846;
	constexpr double HALF_PI = PI / 2;
	constexpr double QUARTER_PI = PI / 4;
	constexpr double TWO_PI = 2 * PI;

	namespace detail
	{
		/// sin on [-pi/4, pi/4] (Taylor to x^19: error < 1e-17)
		inline double sinCore(double x)
		{
			const double x2 = x * x;
			double term = x, sum = x;
			for (int n = 1; n <= 9; ++n)
			{
				term *= -x2 / double((2 * n) * (2 * n + 1));
				sum += term;
			}
			return sum;
		}
		/// cos on [-pi/4, pi/4]
		inline double cosCore(double x)
		{
			const double x2 = x * x;
			double term = 1.0, sum = 1.0;
			for (int n = 1; n <= 9; ++n)
			{
				term *= -x2 / double((2 * n - 1) * (2 * n));
				sum += term;
			}
			return sum;
		}
		/// \p x reduced to [-pi/4, pi/4], \p quadrant: how many quarter turns were taken off
		inline double reduce(double x, int& quadrant)
		{
			// whole turns first (the simulation's angles are small: this is exact enough)
			x -= TWO_PI * std::floor(x / TWO_PI + 0.5);
			const double q = std::floor(x / HALF_PI + 0.5);
			quadrant = ((int)q % 4 + 4) % 4;
			return x - q * HALF_PI;
		}
		/// atan on [0, 1]
		inline double atanUnit(double x)
		{
			// atan(x) = 2 atan(x / (1 + sqrt(1 + x^2))): twice, |x| <= tan(pi/16) ~ 0.199
			const double y1 = x / (1.0 + std::sqrt(1.0 + x * x));
			const double y = y1 / (1.0 + std::sqrt(1.0 + y1 * y1));
			const double y2 = y * y;
			double term = y, sum = y;
			for (int n = 1; n <= 12; ++n)
			{
				term *= -y2;
				sum += term / double(2 * n + 1);
			}
			return 4.0 * sum;
		}
	}

	inline double sin(double x)
	{
		int q = 0;
		const double r = detail::reduce(x, q);
		switch (q)
		{
		case 0: return detail::sinCore(r);
		case 1: return detail::cosCore(r);
		case 2: return -detail::sinCore(r);
		default: return -detail::cosCore(r);
		}
	}

	inline double cos(double x)
	{
		int q = 0;
		const double r = detail::reduce(x, q);
		switch (q)
		{
		case 0: return detail::cosCore(r);
		case 1: return -detail::sinCore(r);
		case 2: return -detail::cosCore(r);
		default: return detail::sinCore(r);
		}
	}

	inline double atan(double x)
	{
		if (x < 0)
			return -atan(-x);
		if (x > 1.0)
			return HALF_PI - detail::atanUnit(1.0 / x);
		return detail::atanUnit(x);
	}

	inline double atan2(double y, double x)
	{
		if (x > 0)
			return atan(y / x);
		if (x < 0)
			return y >= 0 ? atan(y / x) + PI : atan(y / x) - PI;
		if (y > 0)
			return HALF_PI;
		if (y < 0)
			return -HALF_PI;
		return 0.0;
	}

	inline float sin(float x) { return (float)sin((double)x); }
	inline float cos(float x) { return (float)cos((double)x); }
	inline float atan2(float y, float x) { return (float)atan2((double)y, (double)x); }
}
