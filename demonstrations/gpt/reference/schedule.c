/* A prepared schedule belongs to one immutable model revision and one
 * ordered run. No derived state is persisted across an update or reload. */
#include "tiles.h"

struct Schedule {
    Model *owner;
    unsigned age;
    Family family;
    int n, rank, next;
    MeshValue *w[2];
    Cell *input;
    double *saved;
};

int schedule_current(const Run *r)
{
    const struct Schedule *s=r->schedule;
    const Model *m=r->model;
    return s && s->owner==m && s->age==m->step && s->family==m->shape.family &&
           s->n==m->shape.n && s->rank==m->shape.rank;
}

void schedule_open(Run *r)
{
    Model *m=r->model;
    Layout l=m->shape;
    CHECK(!r->schedule && r->limit>0 && r->limit<=T);
    struct Schedule *s=space(1,sizeof *s);
    r->schedule=s;
    s->owner=m;
    s->age=m->step;
    s->family=l.family;
    s->n=l.n;
    s->rank=l.rank;
    if (l.family==STRUCTURED) {
        s->w[0]=tile_weights(UP_MAP,l.rank,m->w+l.block[0].up);
        s->w[1]=tile_weights(DOWN_MAP,l.rank,m->w+l.block[0].down);
        s->input=space(F,sizeof(Cell));
        s->saved=space((size_t)2*MID*l.rank*r->limit,sizeof(double));
    } else {
        CHECK(l.family==EXPANDED && l.n==16);
        s->w[0]=tile_weights(CAUSAL_ROW,1,m->w+l.factor);
        s->input=space(K*(1+r->limit),sizeof(Cell));
        s->saved=space(AXES*r->limit*(r->limit+1)/2,sizeof(double));
    }
}

void schedule_close(Run *r)
{
    struct Schedule *s=r->schedule;
    mesh_value_release(s->w[0]);
    mesh_value_release(s->w[1]);
    free(s->input);
    free(s->saved);
    free(s);
    r->schedule=NULL;
}

const double *saved_row(const Run *r, int t, int slot)
{
    if (!r->schedule)
        return NULL;
    CHECK(schedule_current(r) && t>=0 && t<r->limit);
    struct Schedule *s=r->schedule;
    if (s->family==STRUCTURED) {
        CHECK(slot==0 || slot==1);
        return s->saved+(2*t+slot)*MID*s->rank;
    }
    CHECK(slot>=0 && slot<=t);
    return s->saved+AXES*(t*(t+1)/2+slot);
}

static double store(Cell v, double divisor, const double *w, const double *input,
                    int rank, int down, int index)
{
    double lo=v.lo/divisor, hi=v.hi/divisor;
    CHECK(lo*divisor==v.lo && hi*divisor==v.hi);
    MeshInterval box={lo,hi};
    double x;
    if (fits_cell(box)) {
        x=certified(box);
        CHECK(x==(float)(v.x/divisor));
    } else {
        CHECK(w && input && divisor==1);
        x=ff_refine(rank,down,w,input,index,box,1);
    }
    ++meter.tile_stores;
    meter.tile_width=fmax(meter.tile_width,nextafter(hi-lo,INFINITY));
    double radius=fmax(fabs(lo-x),fabs(hi-x));
    meter.tile_error=fmax(meter.tile_error,nextafter(radius,INFINITY));
    return x;
}

void schedule_ff(Run *r, int t, int down, const double *x, double *y)
{
    CHECK(schedule_current(r) && t>=0 && t<r->limit);
    struct Schedule *s=r->schedule;
    int mid=MID*s->rank;
    tile_points(s->input,x,down ? F:D);
    MeshBlob b=tile_execute(down ? DOWN_MAP:UP_MAP,s->rank,s->w[down],s->input);
    const Cell *v=b.data;
    double *slot=s->saved+(2*t+down)*mid;
    for (int i=0; i<mid; ++i)
        slot[i]=v[i].x;
    Block first=r->model->shape.block[0];
    const double *w=r->model->w+(down ? first.down:first.up);
    for (int i=0; i<(down ? D:F); ++i)
        y[i]=store(v[mid+i],1,w,x,s->rank,down,i);
    mesh_blob_release(meter.ctx,&b);
}

void schedule_scores(Run *r, Layer *l, int t, double *scores)
{
    CHECK(schedule_current(r) && t>=0 && t<r->limit);
    struct Schedule *s=r->schedule;
    /* Replay begins at zero. Only keys strictly preceding this row
     * are imported. The current key is transformed exactly once. */
    if (t==0)
        s->next=0;
    CHECK(s->next==t);
    tile_points(s->input,l->q,K);
    tile_points(s->input+K,l->k,K);
    MeshBlob b=tile_execute(CAUSAL_ROW,t+1,s->w[0],s->input);
    const Cell *v=b.data;
    for (int i=0; i<K; ++i)
        l->z[i]=v[i].x;
    if (t+1<r->limit)
        memcpy(s->input+(t+2)*K,v,K*sizeof(Cell));
    for (int j=0; j<AXES*(t+1); ++j)
        s->saved[AXES*t*(t+1)/2+j]=v[K+j].x;
    for (int j=0; j<=t; ++j)
        scores[j]=store(v[K+AXES*(t+1)+j],256,NULL,NULL,0,0,0);
    ++s->next;
    mesh_blob_release(meter.ctx,&b);
}
