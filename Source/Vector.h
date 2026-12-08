#ifndef HOLLOW_VECTOR_HEADER
#define HOLLOW_VECTOR_HEADER

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct vector {
	void *data;
	size_t lenght, capacity, element_size;
} vector;

void vector_append(vector *vec, const void *value);
void vector_pop(vector *vec, void *out_value);
void vector_free(vector *vec);
bool vector_resize(vector *vec, size_t new_capacity);
void *vector_get(vector *vec, size_t index);

#define VECTOR_AUTO __attribute__((cleanup(vector_free))) vector

#define VECTOR_INIT(type)                                                      \
	(vector)                                                               \
	{                                                                      \
		.data = nullptr, .lenght = 0, .capacity = 0,                   \
		.element_size = sizeof(type)                                   \
	}

#define VECTOR_RESIZE(vec, new_cap) vector_resize((vec), (new_cap))

#define VECTOR_APPEND(vec, type, val) vector_append((vec), &(type){(val)})

#define VECTOR_GET(vec, type, index)                                           \
	(*(type *)vector_get((vec), (size_t)(index)))

#endif
