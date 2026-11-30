#include <assert.h>
#include <malloc.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>

#ifndef minway
#  define minway 1		/* Minimum associativity */
#endif
#ifndef maxway
#  define maxway 4		/* Maximum cache lines per set */
#endif
#ifndef minsize
#  define minsize (4*1024)	/* Minimum cache size */
#endif
#ifndef maxsize
#  define maxsize (64*1024)	/* Maximum cache size */
#endif
#ifndef minline
#  define minline 16		/* Minimum cache line size */
#endif
#ifndef maxline
#  define maxline 64		/* Maximum cache line size */
#endif
#ifndef mnsets
#  define mnsets (maxsize/minline)/* Maximum number of sets */
#endif

#ifndef PREFETCH
#define PREFETCH 0
#endif

// Control where data is placed in memory.
// When CUSTOM_MEMORY_LAYOUT is 0, the linker determines the layout.
// Otherwise, the vectors are stored consecutively in a single array.
#ifndef CUSTOM_MEMORY_LAYOUT
#define CUSTOM_MEMORY_LAYOUT 1
#endif

#ifdef MAIN
// Avoid maintaining a table of 64-bit addresses.
// Use this data section marker as the base address for the access history.
int __cache_data_start__=1;
#else
extern int __cache_data_start__;
#endif

#ifdef MAIN
unsigned long long am=0;	 /* Incremented on each memory access */
long long  LRU[mnsets][maxway];  /* Cache line recency */
unsigned long long ETIQ[mnsets][maxway];
                                /* Tags for the cache lines */

int line=minline,			/* Cache line size */
  size=minsize,				/* Cache size */
  way=minway,				/* Associativity */
  nlines=minsize/minline,               /* Number of cache lines */
  nsets=minsize/(minline*minway);	/* Number of sets */

int l2line, l2size, l2way, l2nlines, l2nsets ;
                               /* Base-2 logarithms of the preceding values */

// Cache statistics
unsigned int occupation=0;// Number of occupied cache lines
unsigned long long  dc=0, // Total cache misses
  dcob=0,                 // Compulsory misses
  dcco=0,                 // Conflict misses
  dcca=0;                 // Capacity misses

unsigned long long  *hist_line=NULL;     // Track whether each line has been accessed.
                                // The table is treated as a bit array.
int hist_line_size=(1<<20);     // Size in bytes of the access history used to classify misses.
                                // One bit per cache line address.
				// A 1 MiB table covers 8 Mi cache lines.
unsigned long long hline_start; // Data section base address in cache line units
#endif

void initcache();
void ac(void* z);
void print_cache_stats(FILE *f, int n);

// Iterate through all cache configurations.
#define LOOP_CACHE_CONFIG  for (size=minsize;  size <maxsize+1;printf("Cache size: %d bytes\n",size),size+=size) \
    for (line=minline;line <maxline+1;line+=line) \
      for (way=minway;way<maxway+1;way+=way)

#ifdef MAIN
static int l2(int n) // Return the base-2 logarithm of n.
{
  int l;
# if defined(__GNUC__) || defined(__clang__)
  l=__builtin_ctz(n);
# else
  l=0;
  unsigned int nn=n; while(nn&&!(nn&1)){l++;nn>>=1;} // Portable fallback
# endif
  if(n != 1<<l){
      fprintf(stderr,"Cache configuration values must be powers of two\n");
      exit(1);
    }
  return l;
}

void initcache(){

  nsets= size/(way*line);
  assert(nsets <= mnsets);

  nlines=nsets*way;

  /* Reset the tags and recency information. */
  am=0;
  dc=0;
  for (int j=0; j<nsets;j++)
    for (int k=0;k<way;k++)
      {
	LRU[j][k]=-1; ETIQ[j][k]=0;
      }


  // Compute base-2 logarithms.
  l2line =   l2(line);
  l2size =  l2(size);
  l2way =  l2(way);
  l2nlines =  l2(nlines);
  l2nsets =  l2(nsets);

  // Reset statistics.
  dcob=dcco=dcca=occupation=0;
  if(! hist_line)   hist_line = calloc(hist_line_size,1);
  else memset(hist_line,0,hist_line_size);
  hline_start=((unsigned long long)&__cache_data_start__)>>l2line;


}

static int iba (int index)
{
  /* Return the index of the least recently used line. */
  int j, i=0;
  long long s=0;
  s=LRU[index][0];
  for (j=1;j<way;j++)
    if (s>LRU[index][j])
      {
	s=LRU[index][j];
	i=j;
      }
  return (i);
}

// Track which lines have appeared in the cache.
// The history identifies compulsory misses.
// Return zero for a new line and nonzero for a previously seen line.
// Record the line in the access history.
// adl is a cache line address.
static unsigned deja_vu(unsigned long long adl)
{
  // Reduce the address to an index into the history.
  // On Linux, ASLR can place the data segment at different addresses.
  // The addresses can span 64 bits.
  // Keep the history table small by using relative addresses.
  // Compute these relative to the data segment marker.
  // The marker avoids platform-specific segment lookup.
  // Use the marker's address as the base.
  // Store one bit per line in an array of long long values.
  unsigned long long rel=adl-hline_start;	// Line address relative to the data marker
  const long long msk = 0x3fll;			// Keep the six least significant bits.
  unsigned long long val= 1ll << (rel & msk) ;  // Bit mask for the cache line
  unsigned long long relmsb=rel>>6;             // High bits select the history word.
  unsigned long long ret=hist_line[relmsb]&val; // Previous state of the bit
  hist_line[relmsb] |= val;                     // Mark the line as seen.
  return (ret != 0) ;				// Return whether the line was already seen.
}

static int cache( unsigned long long adresse,int prefetch)
{	// Access the cache and update tags and recency.
        // Return 1 on a cache miss and 0 on a hit.
	// A prefetch value of 1 marks a prefetch access.
  unsigned int index,set,j;
  unsigned long long adl, tag;

  adl=adresse>>l2line;
  tag = adl>>l2nsets;
  index=adl&(nsets-1);


  // Look for a matching tag.
  // Update the recency timestamp on a demand hit.
  // A prefetch hit leaves recency unchanged.
    for (set=0;set<way;set++)
      if (ETIQ[index][set]==tag)
        {
          if(!prefetch)
            LRU[index][set]=am;
          return (0);
        }


  // Handle a cache miss.
  j= iba(index);         // Select the least recently used line for replacement.
  ETIQ[index][j]=tag;    // Store the new tag.
  if (LRU[index][j]==-1) // This line has never been used.
    occupation++;
  // Insert a prefetched line as least recently used.
  // Otherwise, store the current access counter.
  if (! prefetch)
    LRU[index][j]=am;
  else
    LRU[index][j]=1ll; // Mark the line as least recently used.

  // Classify the miss.
  // A line that has never been accessed causes a compulsory miss.
  if(!prefetch) {
    if(! deja_vu(adl)){
      dcob++;
    } else {
      // Count other misses as conflict if the cache has free lines, or capacity if full.
      int non_plein = (occupation < nlines);
      dcco += non_plein;
      dcca += !non_plein;
    }
  }
  return (1);
}


void print_cache_stats(FILE *f, int n){
  float aam=am;
  fprintf(f,"%d\t%d\t%d\t%d\t%.4f\t%.4f\t%.4f\t%.4f\n",size,way, line, n,dc/aam,dcob/aam,dcco/aam,dcca/aam);
}


//void ac(unsigned long long ad)
void ac(void * ad)
{	/* Access the cache at address ad. */
  int d;
  am++;
  d=cache((unsigned long long)ad,0);
  dc+=d;
#if PREFETCH
  cache((unsigned long long)ad+line,1);
#endif
}

#endif
