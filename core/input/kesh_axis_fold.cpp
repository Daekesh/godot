// Copyright Matthew Chapman (Daekesh). All Rights Reserved.

#include "core/input/kesh_axis_fold.h"

Vector2 kesh_fold_axis_values(const Vector<KeshAxisContribution> &p_contributions) {
	real_t furthest_negative_x = 0.0;
	real_t furthest_negative_y = 0.0;
	real_t furthest_positive_x = 0.0;
	real_t furthest_positive_y = 0.0;

	for (const KeshAxisContribution &contribution : p_contributions) {
		if (!contribution.is_live()) {
			continue; // in-deadzone or exactly zero: no answer, no vote
		}
		const Vector2 value = contribution.scaled_value();
		furthest_negative_x = MIN(furthest_negative_x, value.x);
		furthest_positive_x = MAX(furthest_positive_x, value.x);
		furthest_negative_y = MIN(furthest_negative_y, value.y);
		furthest_positive_y = MAX(furthest_positive_y, value.y);
	}

	return Vector2(furthest_negative_x + furthest_positive_x, furthest_negative_y + furthest_positive_y);
}
