/*
 * mm-naive.c - The fastest, least memory-efficient malloc package.
 *
 * In this naive approach, a block is allocated by simply incrementing
 * the brk pointer.  A block is pure payload. There are no headers or
 * footers.  Blocks are never coalesced or reused. Realloc is
 * implemented directly using mm_malloc and mm_free.
 *
 * NOTE TO STUDENTS: Replace this header comment with your own header
 * comment that gives a high level description of your solution.
 */
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <unistd.h>
#include <string.h>

#include "mm.h"
#include "memlib.h"

/*********************************************************
 * NOTE TO STUDENTS: Before you do anything else, please
 * provide your team information in the following struct.
 ********************************************************/
team_t team = {
    /* Team name */
    "ateam",
    /* First member's full name */
    "Harry Bovik",
    /* First member's email address */
    "bovik@cs.cmu.edu",
    /* Second member's full name (leave blank if none) */
    "",
    /* Second member's email address (leave blank if none) */
    ""};
/* single word (4) or double word (8) alignment */
#define ALIGNMENT 8
/* size를 정렬(올림)해서 10진수 정수로 반환하는 매크로

(size) + (ALIGNMENT - 1)
size와 올림을 위해 7(ALIGNMENT - 1)을 더함
그 값을 비트 연산자가 2진수로 변환함

Ex. size = 6 
6 + 7 = 13
13 => 00001101(& 비트 연산자가 10진수를 2진수로 변환)

~0x7 (16진수)
~00000111
11111000

00001101 & 11111000
00001000 => 8

7을 정렬해서 8로 반환
*/
#define ALIGN(size) (((size) + (ALIGNMENT - 1)) & ~0x7)

//두 수 중 더 큰 값 반환
#define MAX(a, b) ((a > b) ? a : b)

//size_t값은 환경에 따라 다름 => ALIGN매크로로 통일 시켜줌
#define WSIZE (ALIGN(sizeof(size_t)))
#define DSIZE (2*WSIZE)
#define CHUNKSIZE (1<<12)//2의 12승(4096 byte)

//헤더/푸터의 내용인 크기size와 할당여부값alloc을 결정
#define PACK(size, alloc) ((size)|(alloc))

//헤더/푸터의 값(이진, 크기+플래그) 확인
#define GET(p) (*(size_t *)(p))

//헤더/푸터의 값(이진, 크기+플래그)을 value로 수정
#define PUT(p, value) (*(size_t *)(p) = value)

//헤더푸터의 값을 이진으로 받아서 GET(p) 뒤 3비트 무시한 헤더푸터 값이 의미하는 크기를 반환
#define GET_SIZE(p) (GET(p) & ~0x7)

//헤더푸터의 값을 이진으로 받아서GET(p) 마지막 1bit가 나타내는 할당여부(0/1) 반환
#define GET_ALLOC(p) (GET(p) & 0x1)

//헤더와 푸터 
#define HDRP(bp) ((char *)(bp)-WSIZE) //현bp블록의 헤더주소
#define FTRP(bp) ((char *)(bp) + GET_SIZE(HDRP(bp))-DSIZE) //현bp블록의 푸터 주소

//앞뒤 블록
#define NEXT_BLKP(bp) ((char *)bp + GET_SIZE(HDRP(bp)))
#define PREV_BLKP(bp) ((char *)bp - GET_SIZE((char *)(bp)-DSIZE))

static char *heap_listp; //cur과 유사

//first-fit으로 찾은 asize 크기 이상의 블럭 주소 반환
void *find_fit(size_t asize);

//bp에 size크기의 블럭 할당
void place(void *bp, size_t size);

//bp블럭의 앞뒤 중 가용 블럭이 있다면 통합해서 블럭 주소 반환
void *coalesce(void *bp);

//word를 정렬한 크기 만큼 힙 확장 & 프롤로그&에필로그 블럭 배치
void *extend_heap(size_t word);

/*
 * mm_init - initialize the malloc package.
 * 인자 void:매개변수가 하나도 없다
 */
int mm_init(void)
{   
    //실패 시 -1리턴
    heap_listp = mem_sbrk(4*WSIZE);
    if(heap_listp == (void  *)-1)
        return -1;

    //패딩 블록
    PUT(heap_listp, 0);

    //프롤로그 블록(헤더&풋터) => DSIZE
    PUT(heap_listp + (1*WSIZE), PACK(DSIZE, 1)); //프롤로그 블럭의 헤더 값 설정
    PUT(heap_listp + (2*WSIZE), PACK(DSIZE, 1)); //프롤로그 블럭의 푸터 값 설정

    //에필로그 블록, 헤더만 구성, 헤더(0, 1)
    //크기를 0이라고 설정 => pack의 첫번째 인자 0
    PUT(heap_listp + (3*WSIZE), PACK(0, 1)); 

    //heap_listp를 프롤로그 블럭 후로 배치
    heap_listp += DSIZE; 
    
    //힙 확장: 최초 가용 블럭 1개
    if(extend_heap(CHUNKSIZE/WSIZE) == NULL)
        return -1;

    return 0;
}

/*
 * mm_malloc - Allocate a block by incrementing the brk pointer.
 *     Always allocate a block whose size is a multiple of the alignment.
 */
void *mm_malloc(size_t size)
{
    size_t asize; //size를 align(정렬한) 크기
    size_t extendsize;
    char * bp;

    //할당 요청 크기가 0: 종료
    if(size == 0)
        return NULL;

    if(size <= DSIZE)
        asize = 2*DSIZE;
    else
        asize = DSIZE * ((size + DSIZE + (DSIZE-1)) / DSIZE);

    //가장 적합한 블록의 페이로드 포인터 bp에 대입
    bp = find_fit(asize);
    if(bp != NULL){
        place(bp, asize);
        return bp;
    }

    //적합한 블록을 못찾은 경우 => CHUNKSIZE크기로 힙을 늘려야 함
    extendsize = MAX(asize, CHUNKSIZE); //확장 해야 하는 크기
    //힙 확장 후, 할당할 블록의 페이로드 시작 주소 반환
    //실패 시 예외처리
    if((bp = extend_heap(extendsize/WSIZE)) == NULL) {
        printf("!!!DEBUG %ld:\n", extendsize);
        return NULL;
    }

    //힙 확장 후 할당
    place(bp, asize);
    return bp;
    
}

/*
 * mm_free - Freeing a block does nothing.
 */
void mm_free(void *bp)
{
    if(bp == NULL)
        return;

    //블럭 크기 가져오기
    size_t size = GET_SIZE(HDRP(bp));

    //헤더 플래그(1->0) 바꾸기
    PUT(HDRP(bp), PACK(size, 0));
    PUT(FTRP(bp), PACK(size, 0));

    //앞뒤의 가용블럭과 통합
    coalesce(bp);

    //printf("해제 요청 주소: %p, 블럭 크기: %zu \n", bp, size);
}

/*
 * mm_realloc - Implemented simply in terms of mm_malloc and mm_free
 */
void *mm_realloc(void *ptr, size_t size)
{
    if(ptr == NULL)
        return mm_malloc(size);

    if(size == 0){
        mm_free(ptr);
        return NULL;
    }

    void *oldptr = ptr;
    void *newptr;
    size_t copySize;

    newptr = mm_malloc(size);
    if (newptr == NULL)
        return NULL;

    copySize = *(size_t *)((char *)oldptr - WSIZE);

    if (size < copySize)
        copySize = size;

    memcpy(newptr, oldptr, copySize);
    mm_free(oldptr);
    return newptr;
}

//보조 함수1: 힙 확장(mem_sbrk) & 확장한 힙에 프롤로그&에필로그 블럭 만들기
void *extend_heap(size_t word){
    char *bp;

    //size:word를 정렬한(WSIZE의 배수로 맞추는) 크기
    size_t size = (word%2) ? (word+1)*WSIZE : word*WSIZE;

    //블럭 시작 주소 반환 받음 & 힙 확장
    if((long)(bp = mem_sbrk(size)) == -1)
        return NULL;

    //프롤로그 블록
    ////헤더(크기:size, 할당: 가용 상태0)
    PUT(HDRP(bp), PACK(size, 0));
    ////푸터(크기:size, 할당: 가용 상태0)
    PUT(FTRP(bp), PACK(size, 0));

    //에필로그 블럭 헤더
    PUT(HDRP(NEXT_BLKP(bp)), PACK(0, 1));
    
    //앞뒤 블럭과 통합시켜보고 반환
    return coalesce(bp);
}

//보조 함수2: first Fit탐색
//인자 asize: Aligned Size
void *find_fit(size_t asize){
    void *bp;

    //질문.. 초기값이 cur?이어야 할지, 힙의 처음이어야 할지
    //for(bp = mem_heap_lo(); GET_SIZE(HDRP(bp)) > 0; bp=NEXT_BLKP(bp)){
    for(bp = heap_listp; GET_SIZE(HDRP(bp)) > 0; bp=NEXT_BLKP(bp)){
        
        //빈 블록&asize를 담을 수 있는 크기이면 => 해당 블럭의 주소를 반환&종료
        if(!GET_ALLOC(HDRP(bp)) && (GET_SIZE(HDRP(bp)) >= asize)){
            return bp;
        }

    }

    //현재까지 쓴 힙 전부 순회했지만 가용블럭이 없으면 null반환
    return NULL;
}

/*보조 함수3: 가용블럭에 asize만큼 할당하고 그 외는 분할
예시: 크기 10인 블럭에 asize=3만 쓰면 나머지 7은 가용블럭으로 2블럭으로 분할
포인트: 현 블럭의 일부만 사용하고 나머지를 가용블럭을 

질문: 왜 인자 bp의 타입이 char *가 아니고 void *일까?
외부 인터페이스 호환성과 범용성을 위해서
*/
void place(void *bp, size_t asize){

    //bp블럭의 크기
    size_t csize = GET_SIZE(HDRP(bp));

    //현 csize가 할당+가용으로 분할할 수 있는 크기인지
    //최소 여유공간 2*DSIZE: 가용블럭의 헤더푸터(DSIZE) + payload최소크기(DSIZE)
    if((csize-asize) >= (2*DSIZE)){

        //앞 블럭: asize만큼 할당
        PUT(HDRP(bp), PACK(asize, 1));
        PUT(FTRP(bp), PACK(asize, 1));

        //bp를 다음 블럭의 페이로드 시작주소로 보내기
        bp = NEXT_BLKP(bp);

        //다음 블럭: 나머지크기(csize-asize)만큼 가용블럭(0)으로 설정
        PUT(HDRP(bp), PACK(csize-asize , 0));
        PUT(FTRP(bp), PACK(csize-asize , 0));
    }
    //분할하기 충분하지 않은 크기인 경우 가용블럭 생성 불가 -> 내부 단편화
    else{
        PUT(HDRP(bp), PACK(csize, 1));
        PUT(FTRP(bp), PACK(csize, 1));
    }
}

//앞뒤 블럭이 가용 블럭일 때 통합하는 경우
void *coalesce(void *bp){

    //앞뒤 블럭의 할당값(0 or 1)
    size_t prev_alloc = GET_ALLOC(FTRP(PREV_BLKP(bp)));
    size_t next_alloc = GET_ALLOC(HDRP(NEXT_BLKP(bp)));
    size_t size = GET_SIZE(HDRP(bp));

    //1. 앞 뒤 둘 다 1인 경우 => 통합 X 
    if(prev_alloc && next_alloc)
        return bp;

    //2. 뒤 블럭과 통합하는 경우
    else if(prev_alloc && !next_alloc) {

        //크기 갱신, 현 크기+뒤블럭 크기
        size += GET_SIZE(HDRP(NEXT_BLKP(bp)));

        //현 블럭의 헤더, 크기&할당 플래그
        PUT(HDRP(bp), PACK(size, 0));
        //다음 블럭의 푸터, 크기&할당 플래그
        PUT(FTRP(bp), PACK(size,0));

    }
    //3. 앞 블럭과 통합하는 경우
    else if(!prev_alloc && next_alloc){

        size += GET_SIZE(HDRP(PREV_BLKP(bp)));

        //앞블럭의 헤더 크기 값 갱신
        PUT(FTRP(bp), PACK(size, 0));
        PUT(HDRP(PREV_BLKP(bp)), PACK(size, 0));

        //bp를 앞블럭 페이로드 시작주소로 변경
        bp = PREV_BLKP(bp);
    }
    //앞뒤모두 통합하는 경우
    else{
        size += GET_SIZE(HDRP(PREV_BLKP(bp))) 
        + GET_SIZE(HDRP(NEXT_BLKP(bp)));

        //앞블럭의 헤더 수정
        PUT(HDRP(PREV_BLKP(bp)), PACK(size, 0));
        //뒷 블럭의 푸터 수정
        PUT(FTRP(NEXT_BLKP(bp)), PACK(size, 0));

        //bp를 앞블럭 페이로드 시작주소로 변경
        bp = PREV_BLKP(bp);
    }
    
    return bp;
}
