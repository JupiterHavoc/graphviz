/**
 * @file
 * @brief Subset of abstract graph library for use in Network Simplex (ns.c),
 * based on cgraph/cgraph.h
 * @ingroup network_simplex
 *
 * Declarations from lib/cgraph/cgraph.h simplified and renamed "ns_*" for use
 * in ns.c after renaming.
 */

/*************************************************************************
 * Copyright (c) 2011 AT&T Intellectual Property
 * All rights reserved. This program and the accompanying materials
 * are made available under the terms of the Eclipse Public License v2.0
 * which accompanies this distribution, and is available at
 * https://www.eclipse.org/org/documents/epl-2.0/EPL-2.0.html
 *
 * Contributors: Details at https://graphviz.org
 *************************************************************************/

#pragma once

#include <stddef.h>

/// @cond
#include "ns_types.h"

/// @endcond
typedef struct ns_Agraph_s ns_Agraph_t; ///< graph, subgraph (or hyperedge)
typedef struct ns_Agnode_s ns_Agnode_t; ///< node (atom)

typedef struct ns_Agedge_s ns_Agedge_t; ///< node pair

#ifdef DEBUG
extern ns_Agnode_t *ns_agfstnode(ns_Agraph_t *g);

extern ns_Agnode_t *ns_agnxtnode(ns_Agraph_t *g, ns_Agnode_t *n);
#endif // DEBUG

extern char *ns_agnameof(ns_Agnode_t *n);
extern char *ns_agnameof_graph(ns_Agraph_t *g);
///< returns a string descriptor for the object.

#define ns_agtail(e) ((e)->ns_tail)
#define ns_aghead(e) ((e)->ns_head)
