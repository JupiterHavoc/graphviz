/*************************************************************************
 * Copyright (c) 2011 AT&T Intellectual Property 
 * All rights reserved. This program and the accompanying materials
 * are made available under the terms of the Eclipse Public License v2.0
 * which accompanies this distribution, and is available at
 * https://www.eclipse.org/org/documents/epl-2.0/EPL-2.0.html
 *
 * Contributors: Details at https://graphviz.org
 *************************************************************************/

#ifndef NO_CONFIG  // defined by test_triang.c
#include "config.h"
#endif

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <pathplan/pathutil.h>
#include <pathplan/tri.h>
#include <util/alloc.h>

static const double EPSILON = 1e-7;

static int triangulate(Ppoint_t **pointp, size_t pointn,
                       void (*fn)(void *, const Ppoint_t *), void *vc);

int ccw(Ppoint_t p1, Ppoint_t p2, Ppoint_t p3) {
    double d = (p1.y - p2.y) * (p3.x - p2.x) - (p3.y - p2.y) * (p1.x - p2.x);
    return d > 0 ? ISCW : (d < 0 ? ISCCW : ISON);
}

bool is_ccw(Ppoint_t p1, Ppoint_t p2, Ppoint_t p3) {
    double d = (p1.y - p2.y) * (p3.x - p2.x) - (p3.y - p2.y) * (p1.x - p2.x);
    return d < 0;
}

bool is_cw(Ppoint_t p1, Ppoint_t p2, Ppoint_t p3) {
    double d = (p1.y - p2.y) * (p3.x - p2.x) - (p3.y - p2.y) * (p1.x - p2.x);
    return d > 0;
}

static Ppoint_t point_indexer(void *base, size_t index) {
  Ppoint_t **b = base;
  return *b[index];
}

/* Ptriangulate:
 * Return 0 on success; non-zero on error.
 */
int Ptriangulate(Ppoly_t *polygon, void (*fn)(void *, const Ppoint_t *),
                 void *vc) {
    Ppoint_t **pointp;

    const size_t pointn = polygon->pn;

    pointp = gv_calloc(pointn, sizeof(Ppoint_t*));

    for (size_t i = 0; i < pointn; i++)
	pointp[i] = &(polygon->ps[i]);

    assert(pointn >= 3);
    if (triangulate(pointp, pointn, fn, vc) != 0) {
	free(pointp);
	return 1;
    }

    free(pointp);
    return 0;
}

/* triangulate:
 * Triangulates the given polygon. 
 * Returns non-zero if no diagonal exists.
 */
static int triangulate(Ppoint_t **pointp, size_t pointn,
                       void (*fn)(void *, const Ppoint_t *), void *vc) {
    assert(pointn >= 3);
    Ppoint_t A[3];
    if (pointn > 3) {
	for (size_t i = 0; i < pointn; i++) {
	    const size_t ip1 = (i + 1) % pointn;
	    const size_t ip2 = (i + 2) % pointn;
	    if (isdiagonal(i, ip2, pointp, pointn, point_indexer)) {
		A[0] = *pointp[i];
		A[1] = *pointp[ip1];
		A[2] = *pointp[ip2];
		fn(vc, A);
		size_t j = 0;
		for (i = 0; i < pointn; i++)
		    if (i != ip1)
			pointp[j++] = pointp[i];
		return triangulate(pointp, pointn - 1, fn, vc);
	    }
	}
	return -1;
    } else {
	A[0] = *pointp[0];
	A[1] = *pointp[1];
	A[2] = *pointp[2];
	fn(vc, A);
    }
    return 0;
}

/// is pb between pa and pc?
static bool between(Ppoint_t a, Ppoint_t b, Ppoint_t c) {
    // Cross product to check collinearity: (b-a) x (c-a) == 0
    if ((b.y - a.y) * (c.x - a.x) - (c.y - a.y) * (b.x - a.x) > EPSILON)
        return false;

    // Dot product check: Is B within the segment AC?
    // (b-a) · (c-a) >= 0  AND  (b-c) · (a-c) >= 0
    return ((b.x - a.x) * (c.x - a.x) + (b.y - a.y) * (c.y - a.y) >= -EPSILON) &&
           ((b.x - c.x) * (a.x - c.x) + (b.y - c.y) * (a.y - c.y) >= -EPSILON);
}

// Helper for orientation: returns sign of (q-p) x (r-p)
static double orient(Ppoint_t p, Ppoint_t q, Ppoint_t r) {
    return (q.y - p.y) * (r.x - q.x) - (q.x - p.x) * (r.y - q.y);
}

static bool intersects(Ppoint_t a, Ppoint_t b, Ppoint_t c, Ppoint_t d) {
    // 1. AABB Pre-check (Fast Bailout)
    // Find min/max for segment AB
    double minABx = fmin(a.x, b.x), maxABx = fmax(a.x, b.x);
    double minABy = fmin(a.y, b.y), maxABy = fmax(a.y, b.y);

    // Find min/max for segment CD
    double minCDx = fmin(c.x, d.x), maxCDx = fmax(c.x, d.x);
    double minCDy = fmin(c.y, d.y), maxCDy = fmax(c.y, d.y);

    // If bounding boxes don't overlap (including EPSILON), they can't intersect
    if (maxABx < minCDx - EPSILON || maxCDx < minABx - EPSILON ||
        maxABy < minCDy - EPSILON || maxCDy < minABy - EPSILON) {
        return false;
    }

    // 2. Standard Orientation Test (only if boxes interlap)
    double o1 = orient(a, b, c);
    double o2 = orient(a, b, d);
    double o3 = orient(c, d, a);
    double o4 = orient(c, d, b);

    // General case: segments straddle each other
    if (((o1 > EPSILON && o2 < -EPSILON) || (o1 < -EPSILON && o2 > EPSILON)) &&
        ((o3 > EPSILON && o4 < -EPSILON) || (o3 < -EPSILON && o4 > EPSILON))) {
        return true;
    }

    // 3. Special case: Collinear points (one point lies on the other segment)
    if (fabs(o1) < EPSILON && between(a, c, b)) return true;
    if (fabs(o2) < EPSILON && between(a, d, b)) return true;
    if (fabs(o3) < EPSILON && between(c, a, d)) return true;
    if (fabs(o4) < EPSILON && between(c, b, d)) return true;

    return false;
}

bool isdiagonal(size_t i, size_t ip2, void *pointp, size_t pointn,
                indexer_t indexer) {
    int res;

    /* neighborhood test */
    const size_t ip1 = (i + 1) % pointn;
    const size_t im1 = (i + pointn - 1) % pointn;
    Ppoint_t im1_ppt = indexer(pointp, im1);
    Ppoint_t i_ppt = indexer(pointp, i);
    Ppoint_t ip1_ppt = indexer(pointp, ip1);

    Ppoint_t ip2_ppt = indexer(pointp, ip2);

    /* If P[i] is a convex vertex [ i+1 left of (i-1,i) ]. */
    if (is_ccw(im1_ppt, i_ppt, ip1_ppt))
	res = is_ccw(i_ppt, ip2_ppt, im1_ppt) &&
	      is_ccw(ip2_ppt, i_ppt, ip1_ppt);
    /* Assume (i - 1, i, i + 1) not collinear. */
    else
	res = is_cw(i_ppt, ip2_ppt, ip1_ppt);
    if (!res) {
	return false;
    }

    /* check against all other edges */
    for (size_t j = 0; j < pointn; j++) {
	const size_t jp1 = (j + 1) % pointn;
	if (!(j == i || jp1 == i || j == ip2 || jp1 == ip2))
	    if (intersects
		(i_ppt, ip2_ppt, indexer(pointp, j), indexer(pointp, jp1))) {
		return false;
	    }
    }
    return true;
}
