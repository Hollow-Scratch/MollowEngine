#include "Vector.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool vector_append(vector *vec, const void *value)
{
	if (vec->lenght >= vec->capacity) {
		if (vec->capacity > SIZE_MAX / 2 ||
			!vector_resize(
				vec, vec->capacity ? vec->capacity * 2 : 2)) {
			return false;
		}
	}

	void *target = (char *)vec->data + (vec->lenght * vec->element_size);

	memcpy(target, value, vec->element_size);
	vec->lenght++;
	return true;
}

void vector_pop(vector *vec, void *out_value)
{
	if (vec->lenght == 0) {
		return;
	}

	vec->lenght--;
	if (out_value != nullptr) {
		void *source =
			(char *)vec->data + (vec->lenght * vec->element_size);
		memcpy(out_value, source, vec->element_size);
	}
}

void vector_free(vector *vec)
{
	free(vec->data);
	vec->data = nullptr;
	vec->lenght = 0;
	vec->capacity = 0;
	vec->element_size = 0;
}

bool vector_resize(vector *vec, size_t new_capacity)
{
	if (new_capacity == 0) {
		vector_free(vec);
		return true;
	}
	if (!vec->element_size || new_capacity > SIZE_MAX / vec->element_size) {
		return false;
	}

	void *data = realloc(vec->data, new_capacity * vec->element_size);
	if (!data) {
		return false;
	}
	vec->data = data;
	vec->capacity = new_capacity;

	if (vec->lenght > vec->capacity) {
		vec->lenght = vec->capacity;
	}
	return true;
}

void *vector_get(vector *vec, size_t index)
{
	if (index >= vec->lenght) {
		return nullptr;
	}

	return (char *)vec->data + (index * vec->element_size);
}
