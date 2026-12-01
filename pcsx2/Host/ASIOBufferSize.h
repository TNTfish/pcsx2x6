#pragma once

#include <algorithm>

inline long SelectASIOBufferSize(long requested, long minimum, long maximum, long preferred, long granularity)
{
	if (minimum <= 0 || maximum < minimum)
		return 0;
	const long target = std::clamp(requested > 0 ? requested : preferred, minimum, maximum);
	if (granularity == -1)
	{
		long selected = 1;
		while (selected < target && selected <= maximum / 2)
			selected *= 2;
		return selected >= target && selected >= minimum && selected <= maximum ? selected : 0;
	}
	if (granularity > 0)
	{
		const long steps = (target - minimum) / granularity;
		const long selected = minimum + steps * granularity;
		return selected < target && maximum - selected >= granularity ? selected + granularity : selected;
	}
	return std::clamp(preferred, minimum, maximum);
}
