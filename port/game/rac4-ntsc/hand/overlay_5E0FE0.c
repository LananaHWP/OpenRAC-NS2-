/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */
/* The place and axes of one joint of an object in the world. The matching C returns the matrix by value; its
 * callers pass the result's place themselves ($a0), so the port's C takes it as the first parameter. */
Matrix *func_L00_005E0FE0(Matrix *out, Type1 *self, s32 joint) {
    Matrix m;

    set_rows(&m, self->fC0, self->f10);
    multiply(out, &self->f58[joint], &m);
    return out;
}
