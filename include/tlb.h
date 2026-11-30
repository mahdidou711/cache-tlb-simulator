#define mway 4	/* Maximum cache lines per set */
#define mnsets 1024	/* Maximum cache sets */

#define mtway 4		/* Maximum TLB associativity */
#define mtnsets 32	/* Maximum TLB sets */
#define pagesize 1024	/* Page size in bytes */

int am=0,			/* Incremented on each memory access */
  dc=0,				/* Cache miss count */
  dtlb=0,				/* TLB miss count */
  ETIQ[mnsets][mway],		/* Tags associated with the
				   cache lines */
  LRU[mnsets][mway],		/* Cache line recency */
  tLRU[mtnsets][mtway];		/* TLB entry recency */
unsigned long tETIQ[mtnsets][mtway]; /* TLB entry tags (64 bits) */

int line,			/* Cache line size */
  size,				/* Cache size */
  way,				/* Cache associativity */
  nsets;			/* Number of cache sets */

int tsize,			/* Number of TLB entries */
  tway,				/* TLB associativity */
  tsets;			/* Number of TLB sets */

// Iterate through all configurations.
#define LOOP_CACHE_CONFIG  for (size=4*1024; size <20000;size+=size) \
    for (line=16;line <100;line+=line) \
      for (way=1;way<8;way+=way)

#define LOOP_TLB_CONFIG  for (tsize=8; tsize <20;tsize+=tsize) \
      for (tway=1;tway<=4;tway+=tway)


void initcache(){
  nsets= size /(way*line);

  /* Reset the tags and recency information. */
  am =0;
  dc=0;
  for (int j=0; j<nsets;j++)
    for (int k=0;k<way;k++)
      {
	LRU[j][k]=0; ETIQ[j][k]=0;
      }
}

int iba (int index)
{
  /* Return the index of the least recently used cache line. */
  int j,s, i=0;
  s=LRU[index][0];
  for (j=1;j<way;j++)
    if (s>LRU[index][j])
      {	s=LRU[index][j];i=j;}
  return (i);
}

int cache( unsigned long ad)
{	/* Access the cache and update tags and recency.
	   Return 1 on a cache miss. */
  int index,tag,set,j;
  ad=ad/line;
  tag = ad/nsets;
  index=ad%nsets;
  for (set=0;set<way;set++)
    if (ETIQ[index][set]==tag)
      {
	LRU[index][set]=am;
	return (0);
      }

  j= iba(index);
  ETIQ[index][j]=tag;
  LRU[index][j]=am;
  return (1);

}


void inittlb(){
  tsets = tsize / tway;
  am = 0;
  dtlb = 0;
  for (int j = 0; j < tsets; j++)
    for (int k = 0; k < tway; k++)
      {
	tLRU[j][k] = -1;
	tETIQ[j][k] = 0;
      }
}

int tiba (int index)
{
  /* Return the least recently used TLB entry index in the given set. */
  int j, s, i = 0;
  s = tLRU[index][0];
  for (j = 1; j < tway; j++)
    if (s > tLRU[index][j])
      {
	s = tLRU[index][j];
	i = j;
      }
  return (i);
}

int tlb( unsigned long ad)
{
  /* Access the TLB, update tags and recency, and return 1 on a miss. */
  unsigned long page = ad / pagesize;
  unsigned long tag = page / tsets;
  int index = page % tsets;
  int set, j;

  for (set = 0; set < tway; set++)
    if (tLRU[index][set] != -1 && tETIQ[index][set] == tag)
      {
	tLRU[index][set] = am;
	return (0);
      }

  j = tiba(index);
  tETIQ[index][j] = tag;
  tLRU[index][j] = am;
  return (1);
}



void ac(unsigned long z)
{	/* Record the memory access at address z. */
	am++;
//	dc+=cache(z);
	dtlb+=tlb(z);
}

int min (int a, int b)
{
  if (a<b) return a;
  else return b;
}
