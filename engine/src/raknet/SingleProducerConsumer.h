/* -*- mode: c++; c-file-style: raknet; tab-always-indent: nil; -*- */
 /**
 * @file 
 * @brief RakPeer Implementation 
 * Copyright (c) 2003, Rakkarsoft LLC and Kevin Jenkins
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *     * Redistributions of source code must retain the above copyright
 *       notice, this list of conditions and the following disclaimer.
 *     * Redistributions in binary form must reproduce the above copyright
 *       notice, this list of conditions and the following disclaimer in the
 *       documentation and/or other materials provided with the distribution.
 *     * Neither the name of the <organization> nor the
 *       names of its contributors may be used to endorse or promote products
 *       derived from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL <COPYRIGHT HOLDER> BE LIABLE FOR ANY
 * DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
 * ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
 * SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef __SINGLE_PRODUCER_CONSUMER_H
#define __SINGLE_PRODUCER_CONSUMER_H

#include <assert.h>
#include <atomic>

static const int MINIMUM_LIST_SIZE=8;

namespace BasicDataStructures
{
	template <class SingleProducerConsumerType>
	class SingleProducerConsumer
	{
	public:
		SingleProducerConsumer();
		~SingleProducerConsumer();

		// WriteLock must be immediately followed by WriteUnlock.  These two functions must be called in the same thread.
		SingleProducerConsumerType* WriteLock(void);
		void WriteUnlock(void);
		
		// ReadLock must be immediately followed by ReadUnlock. These two functions must be called in the same thread.
		SingleProducerConsumerType* ReadLock(void);
		// Cancelling locks cancels all locks back up to the data passed.  So if you lock twice and cancel using the first lock, the second lock is ignored
		void CancelReadLock(SingleProducerConsumerType* cancelToLocation);
		void ReadUnlock(void);
		
		// Clear is not thread-safe and none of the lock or unlock functions should be called while it is running.
		void Clear(void);
		int Size(void) const; // An ESTIMATE of how many data elements are waiting to be read
	
	private:
		struct DataPlusPtr
		{
			SingleProducerConsumerType object;
			DataPlusPtr *next;
		};
		DataPlusPtr *readAheadPointer, *writeAheadPointer;
		std::atomic<DataPlusPtr*> readPointer;
		std::atomic<DataPlusPtr*> writePointer;
		int listSize;
		std::atomic<int> dataSize;
	};

	template <class SingleProducerConsumerType>
	SingleProducerConsumer<SingleProducerConsumerType>::SingleProducerConsumer()
	{
		// Preallocate circular linked list
		readAheadPointer = new DataPlusPtr;
		readAheadPointer->object = SingleProducerConsumerType();
		DataPlusPtr *cur = readAheadPointer;
		for (listSize = 1; listSize < MINIMUM_LIST_SIZE; listSize++)
		{
			cur->next = new DataPlusPtr;
			cur = cur->next;
			cur->object = SingleProducerConsumerType();
		}
		cur->next = readAheadPointer; // last to next = start (circular)

		readPointer.store(readAheadPointer, std::memory_order_relaxed);
		writePointer.store(readAheadPointer, std::memory_order_relaxed);
		writeAheadPointer = readAheadPointer;
		dataSize.store(0, std::memory_order_relaxed);
	}

	template <class SingleProducerConsumerType>
	SingleProducerConsumer<SingleProducerConsumerType>::~SingleProducerConsumer()
	{
		DataPlusPtr *cur = readPointer.load(std::memory_order_relaxed);
		for (int i = 0; i < listSize; i++)
		{
			DataPlusPtr *next = cur->next;
			delete cur;
			cur = next;
		}
	}

	template <class SingleProducerConsumerType>
	SingleProducerConsumerType* SingleProducerConsumer<SingleProducerConsumerType>::WriteLock( void )
	{
		if (writeAheadPointer->next == readPointer.load(std::memory_order_acquire))
		{
			DataPlusPtr *originalNext = writeAheadPointer->next;
			writeAheadPointer->next = new DataPlusPtr;
			writeAheadPointer->next->object = SingleProducerConsumerType();
			writeAheadPointer->next->next = originalNext;
			++listSize;
		}

		DataPlusPtr *last = writeAheadPointer;
		writeAheadPointer = writeAheadPointer->next;
		return (SingleProducerConsumerType*) last;
	}

	template <class SingleProducerConsumerType>
	void SingleProducerConsumer<SingleProducerConsumerType>::WriteUnlock( void )
	{
		dataSize.fetch_add(1, std::memory_order_relaxed);
		// User is done with the data, allow consumer to observe it with release semantics
		writePointer.store(writePointer.load(std::memory_order_relaxed)->next, std::memory_order_release);
	}

	template <class SingleProducerConsumerType>
		SingleProducerConsumerType* SingleProducerConsumer<SingleProducerConsumerType>::ReadLock( void )
	{
		if (readAheadPointer == writePointer.load(std::memory_order_acquire))
			return 0;

		DataPlusPtr *last = readAheadPointer;
		readAheadPointer = readAheadPointer->next;
		return (SingleProducerConsumerType*)last;
	}

	template <class SingleProducerConsumerType>
		void SingleProducerConsumer<SingleProducerConsumerType>::CancelReadLock( SingleProducerConsumerType* cancelToLocation )
	{
		readAheadPointer = (DataPlusPtr *)cancelToLocation;
	}

	template <class SingleProducerConsumerType>
	void SingleProducerConsumer<SingleProducerConsumerType>::ReadUnlock( void )
	{
		dataSize.fetch_sub(1, std::memory_order_relaxed);
		readPointer.store(readPointer.load(std::memory_order_relaxed)->next, std::memory_order_release);
	}
	
	template <class SingleProducerConsumerType>
	void SingleProducerConsumer<SingleProducerConsumerType>::Clear( void )
	{
		// Shrink the list down to MINIMUM_LIST_SIZE elements
		DataPlusPtr *readPtr = readPointer.load(std::memory_order_relaxed);
		DataPlusPtr *writePtr = readPtr->next;

		while (listSize > MINIMUM_LIST_SIZE)
		{
			DataPlusPtr *next = writePtr->next;
			delete writePtr;
			writePtr = next;
			--listSize;
		}

		readPtr->next = writePtr;
		writePointer.store(readPtr, std::memory_order_relaxed);
		readAheadPointer = readPtr;
		writeAheadPointer = readPtr;
		dataSize.store(0, std::memory_order_relaxed);
	}

	template <class SingleProducerConsumerType>
	int SingleProducerConsumer<SingleProducerConsumerType>::Size( void ) const
	{
		return dataSize.load(std::memory_order_relaxed);
	}
}

#endif

