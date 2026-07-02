/*************************************************************************
 * Copyright (c) 2011 AT&T Intellectual Property 
 * All rights reserved. This program and the accompanying materials
 * are made available under the terms of the Eclipse Public License v2.0
 * which accompanies this distribution, and is available at
 * https://www.eclipse.org/org/documents/epl-2.0/EPL-2.0.html
 *
 * Contributors: Details at https://graphviz.org
 *************************************************************************/


#include "config.h"
#include <limits.h>
#include <ortho/sgraph.h>
#include <ortho/fPQ.h>
#include <util/alloc.h>

void
gsave (sgraph* G)
{
    int i;
    G->save_nnodes = G->nnodes;
    G->save_nedges = G->nedges;
    for (i = 0; i < G->nnodes; i++)
	G->nodes[i].save_n_adj =  G->nodes[i].n_adj;
    // from now on, routing temporarily adds edges; record the touched nodes so
    // reset() can restore them in O(touched) rather than O(nnodes) per edge.
    G->tracking = true;
    G->n_touched = 0;
}

/// record a node whose adjacency was modified during routing, for reset()
static void track(sgraph *G, snode *n) {
    if (G->n_touched == G->touched_cap) {
	size_t cap = G->touched_cap ? 2 * G->touched_cap : 64;
	G->touched = gv_recalloc(G->touched, G->touched_cap, cap, sizeof(snode *));
	G->touched_cap = cap;
    }
    G->touched[G->n_touched++] = n;
}

void
reset(sgraph* G)
{
    // Undo the temporary edges added for the last route. Only the nodes recorded
    // in the touched list had their adjacency changed, so restore just those
    // instead of sweeping all nnodes (which is O(nnodes) per edge, i.e. O(E*V)).
    G->nnodes = G->save_nnodes;
    G->nedges = G->save_nedges;
    for (size_t k = 0; k < G->n_touched; k++) {
	snode *n = G->touched[k];
	if (n->index < G->save_nnodes)
	    n->n_adj = n->save_n_adj;
    }
    G->nodes[G->save_nnodes].n_adj = 0;     // dummy node sn
    G->nodes[G->save_nnodes + 1].n_adj = 0; // dummy node dn
    G->n_touched = 0;
}

void initSEdges(sgraph *g, size_t maxdeg) {
    int i;
    int* adj = gv_calloc(6 * g->nnodes + 2 * maxdeg, sizeof(int));
    g->edges = gv_calloc(3 * g->nnodes + maxdeg, sizeof(sedge));
    for (i = 0; i < g->nnodes; i++) {
	g->nodes[i].adj_edge_list = adj;
	adj += 6;
    }
    for (; i < g->nnodes+2; i++) {
	g->nodes[i].adj_edge_list = adj;
	adj += maxdeg;
    }
}

sgraph *createSGraph(size_t nnodes) {
    sgraph* g = gv_alloc(sizeof(sgraph));

	/* create the nodes vector in the search graph */
    g->nnodes = 0;
    g->nodes = gv_calloc(nnodes, sizeof(snode));
    return g;
}

snode*
createSNode (sgraph* g)
{
    snode* np = g->nodes+g->nnodes;
    np->index = g->nnodes;
    g->nnodes++;
    return np;
}

static void
addEdgeToNode (snode* np, int idx)
{
    np->adj_edge_list[np->n_adj] = idx;
    np->n_adj++;
}

sedge*
createSEdge (sgraph* g, snode* v1, snode* v2, double wt)
{
    sedge* e;
    int idx = g->nedges++;

    e = g->edges + idx;
    e->v1 = v1->index;
    e->v2 = v2->index;
    e->weight = wt;
    e->cnt = 0;

    addEdgeToNode (v1, idx);
    addEdgeToNode (v2, idx);
    if (g->tracking) {
	track(g, v1);
	track(g, v2);
    }

    return e;
}

void
freeSGraph (sgraph* g)
{
    free (g->nodes[0].adj_edge_list);
    free (g->nodes);
    free (g->edges);
    free (g->touched);
    free (g);
}

#include <ortho/fPQ.h>

/* shortest path:
 * Constructs the path of least weight between from and to.
 * 
 * Assumes graph, node and edge type, and that nodes
 * have associated values N_VAL, N_IDX, and N_DAD, the first two
 * being ints, the last being a node*. Edges have a E_WT function 
 * to specify the edge length or weight.
 * 
 * Assumes there are functions:
 *  agnnodes: graph -> int           number of nodes in the graph
 *  agfstnode, agnxtnode : iterators over the nodes in the graph
 *  agfstedge, agnxtedge : iterators over the edges attached to a node
 *  adjacentNode : given an edge e and an endpoint n of e, returns the
 *                 other endpoint.
 * 
 * The path is given by
 *  to, N_DAD(to), N_DAD(N_DAD(to)), ..., from
 */

#define UNSEEN INT_MIN

static snode*
adjacentNode(sgraph* g, sedge* e, snode* n)
{
    if (e->v1==n->index)
	return &g->nodes[e->v2];
    else
	return &g->nodes[e->v1];
}

int shortPath(pq_t *pq, sgraph *g, snode *from, snode *to) {
    snode* n;
    sedge* e;
    snode* adjn;
    int d;
    int   y;

    /* Lazy initialization: rather than resetting N_VAL for every node on every
     * call (O(nnodes) per route, i.e. O(E*V) overall), bump a generation counter
     * and treat any node whose n_seen is not the current generation as UNSEEN.
     */
    if (++g->gen == 0) { // generation wrapped around; clear the stamps once
	for (int x = 0; x < g->nnodes; x++)
	    g->nodes[x].n_seen = 0;
	g->gen = 1;
    }
    const unsigned gen = g->gen;
#define SVAL(np) ((np)->n_seen == gen ? (np)->n_val : UNSEEN)

    PQinit(pq);
    from->n_seen = gen;
    from->n_val = 0;
    if (PQ_insert(pq, from)) return 1;
    N_DAD(from) = NULL;

    while ((n = PQremove(pq))) {
#ifdef DEBUG
	fprintf (stderr, "process %d\n", n->index);
#endif
	N_VAL(n) *= -1;
	if (n == to) break;
	for (y=0; y<n->n_adj; y++) {
	    e = &g->edges[n->adj_edge_list[y]];
	    adjn = adjacentNode(g, e, n);
	    const int aval = SVAL(adjn);
	    if (aval < 0) {
		d = -(N_VAL(n) + E_WT(e));
		if (aval == UNSEEN) {
#ifdef DEBUG
		    fprintf (stderr, "new %d (%d)\n", adjn->index, -d);
#endif
		    adjn->n_seen = gen;
		    N_VAL(adjn) = d;
		    if (PQ_insert(pq, adjn)) return 1;
		    N_DAD(adjn) = n;
		    N_EDGE(adjn) = e;
            	}
		else {
		    if (aval < d) {
#ifdef DEBUG
			fprintf (stderr, "adjust %d (%d)\n", adjn->index, -d);
#endif
			PQupdate(pq, adjn, d);
			N_DAD(adjn) = n;
			N_EDGE(adjn) = e;
		    }
		}
	    }
	}
    }

#undef SVAL
    return 0;
}

