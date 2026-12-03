// C ABI для контура геометрического ядра (D-026).
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

enum { CC_FIELD_UNSET = 0, CC_FIELD_GIVEN = 1, CC_FIELD_COMPUTED = 2, CC_FIELD_INCREMENT = 3 };
enum { CC_KIND_POINT = 0, CC_KIND_LINE = 1, CC_KIND_ARC = 2 };
enum { CC_DIR_CCW = 0, CC_DIR_CW = 1 };
enum {
    CC_STATUS_SOLVED = 0,
    CC_STATUS_MULTIPLE = 1,
    CC_STATUS_UNDERDETERMINED = 2,
    CC_STATUS_CONTRADICTION = 3
};
enum {
    CC_APPEND_OK = 0,
    CC_APPEND_EMPTY = 1,
    CC_APPEND_AMBIGUOUS = 2,
    CC_APPEND_UNRESOLVED_PREVIOUS = 3,
    CC_APPEND_CONTRADICTION = 4,
    CC_APPEND_TAIL_UNRESOLVED = 5,
    CC_APPEND_INVALID_TRANSITION = 6
};

typedef struct {
    double value;
    int state;
} CCField;

typedef struct {
    double x;
    double z;
} CCPoint;

typedef struct {
    double i;
    double k;
} CCArcCenter;

typedef struct {
    CCField length;
    CCField a1;
    CCField a2;
} CCLineInput;

typedef struct {
    CCField i;
    CCField k;
    CCField b1;
    CCField b2;
    int direction;
} CCArcInput;

typedef struct {
    int kind;
    CCField x;
    CCField z;
    CCField radius;
    CCLineInput line;
    CCArcInput arc;
} CCBlock;

typedef struct {
    CCBlock block;
    int tangent_to_previous;
} CCJointBlock;

typedef struct ContourC ContourC;
typedef struct {
    CCBlock block;
    int tangent_to_previous;
    int transition;  // 0: none, 1: chamfer, 2: round
    double size;
    int approach;
} CCTransitionBlock;
typedef struct {
    CCPoint start, end, center;
    double radius;
    int kind, direction, source;
} CCProfilePart;
enum {
    CC_ALLOWANCE_AXES = 0,
    CC_ALLOWANCE_NORMAL = 1,
    CC_ALLOWANCE_STOCK_LEFT = 2,
    CC_ALLOWANCE_STOCK_RIGHT = 3
};
typedef struct {
    double x, z;  // мм: радиусная координата X, либо знаковое смещение по нормали в x
    int mode;
} CCAllowance;
enum {
    CC_RESULT_OK = 0,
    CC_RESULT_INVALID = 1,
    CC_RESULT_UNSOLVED = 2,
    CC_RESULT_GEOMETRY = 3,
    CC_RESULT_BUFFER = 4,
    CC_RESULT_ERROR = 5,
    CC_RESULT_CHOICE = 6, CC_RESULT_TOOL = 7
};
typedef struct {
    int boundary;
    CCPoint first, second;
} CCAllowanceIntersectionChoice;
// Припуск каждого исходного блока; порядок совпадает с contour_block.
// Для запроса размеров передать оба буфера NULL. text_bytes включает завершающий NUL.
// Результат записывается целиком. failed_source — индекс с нуля либо -1.
int contour_allowance_result(ContourC *handle, const CCAllowance *allowances, int count,
                             int scale_x, CCProfilePart *parts, int capacity, char *text,
                             int text_capacity, int *part_count, int *text_bytes,
                             int *failed_source);
// Границы нумеруются с нуля вдоль фактического профиля, включая фаски/скругления.
// choices[b] задаёт вариант 0 или 1. Значение -1 либо отсутствующая запись означает
// незаданный выбор. CC_RESULT_CHOICE возвращает две точки в единицах ядра (X по радиусу)
// и номер границы в choice. В этом случае выходные буферы профиля и текста не заполняются.
int contour_machining_result(ContourC *handle, const CCAllowance *allowances,
                                          int count, const int *choices, int choice_count, double tool_radius, int tool_left, int tool_tip,
                                          int scale_x, CCProfilePart *parts, int capacity,
                                          char *text, int text_capacity, int *part_count,
                                          int *text_bytes, int *failed_source,
                                          CCAllowanceIntersectionChoice *choice);
int contour_allowance_result_with_choices(ContourC *handle, const CCAllowance *allowances,
                                          int count, const int *choices, int choice_count,
                                          int scale_x, CCProfilePart *parts, int capacity,
                                          char *text, int text_capacity, int *part_count,
                                          int *text_bytes, int *failed_source,
                                          CCAllowanceIntersectionChoice *choice);
int contour_append_transition(ContourC *handle, const CCTransitionBlock *input);
CCTransitionBlock contour_transition_block(ContourC *handle, int index);
CCTransitionBlock contour_transition_block_given(ContourC *handle, int index);
int contour_profile(ContourC *handle, CCProfilePart *parts, int capacity);

ContourC *contour_create(void);
void contour_destroy(ContourC *handle);
int contour_append(ContourC *handle, const CCBlock *block);
int contour_append_joint(ContourC *handle, const CCJointBlock *block);
CCJointBlock contour_joint_block(ContourC *handle, int index);
CCJointBlock contour_joint_block_given(ContourC *handle, int index);
int contour_size(ContourC *handle);
int contour_status(ContourC *handle, int index);
CCBlock contour_block(ContourC *handle, int index);
CCPoint contour_start(ContourC *handle, int index);
int contour_output_count(ContourC *handle);
int contour_output_line(ContourC *handle, int index, char *buffer, int buffer_size);
int contour_output_count_scaled(ContourC *handle, int scale_x);
int contour_output_line_scaled(ContourC *handle, int index, int scale_x, char *buffer,
                               int buffer_size);
CCBlock contour_block_given(ContourC *handle, int index);
int contour_alternative_count(ContourC *handle, int index);
CCPoint contour_alternative(ContourC *handle, int index, int which);
int contour_resolve_alternative(ContourC *handle, int index, int which);
// Центры дуги в единицах ядра: I — радиусная координата X, K — Z (мм).
// Count: -1 при ошибке аргументов; get: {0,0} при ошибке; resolve: 0 при успехе, -1 при отказе.
int contour_arc_center_alternative_count(ContourC *handle, int index);
CCArcCenter contour_arc_center_alternative(ContourC *handle, int index, int which);
int contour_resolve_arc_center_alternative(ContourC *handle, int index, int which);
double contour_angle(ContourC *handle, int index);
int contour_turning_preferred(double start_x, double start_z, double previous_angle_rad,
                              double first_x, double first_z, double second_x, double second_z);
void contour_clear(ContourC *handle);
// Independent terminal transition, direction: 0=+Z, 1=+X, 2=-Z, 3=-X.
int contour_set_end(ContourC *handle, int kind, double size, int direction);

#ifdef __cplusplus
}
#endif
