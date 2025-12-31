#include <stdio.h>
#include <stdlib.h>
#include "coroutine.h"
#define MAX_SIZE 5

int queue[MAX_SIZE];
int q_front = 0;
int q_rear = 0;
int q_num = 0;

int inqueue(int data){
	int temp = (q_rear+1)%MAX_SIZE;
	if(temp == q_front) return -1;
	queue[q_rear] = data;
	q_num++;
	q_rear = temp;
	return 0;
}

int dequeue(int *data){
	if(q_rear == q_front) return -1;
	*data = queue[q_front];
	q_num--;
	q_front = (q_front+1)%MAX_SIZE;
	return 0;
}

void *producer(){
	int data = 0;
	printf("into producer...\n");
	while(1){
		if((q_rear+1)%MAX_SIZE == q_front){
			printf("queue is full, yielding...\n");
			co_yield(NULL, NULL);
		}
		inqueue(data);
		printf("produce %d\n", data);
		printf("queue has %d items\n", q_num);
		data++;
		//co_yield(NULL, NULL);
	}
	return "pro";
}

void *consumer(){
	int data;
	printf("into consumer...\n");
	while(1){
		if(q_rear == q_front){
			printf("queue is empty, yielding...\n");
			co_yield(NULL, NULL);
		}
		dequeue(&data);
		printf("consume %d\n", data);
		printf("queue has %d items\n", q_num);
		//co_yield(NULL, NULL);
	}
	return "con";
}

int main(){
	struct coroutine *pro = co_new(producer, 1024*1024);
	struct coroutine *con = co_new(consumer, 1024*1024);
	
	printf("main is runing\n");
	for(int i = 0; i<10; i++){
		co_resume(pro, NULL, NULL);
		co_resume(con, NULL, NULL);
	}
	co_free(pro);
	co_free(con);

	return 0;
}



