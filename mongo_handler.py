import sys
import argparse
from datetime import datetime
import pymongo
from pymongo import MongoClient

# MongoDB Connection String from User
MONGO_URI = "mongodb+srv://KunT:J9c2fsy9DY!6.sk@kunt.bzvlusz.mongodb.net/dataInIoT"
DB_NAME = "dataInIoT"
COLLECTION_NAME = "sensor_AHT20"

def get_database():
    try:
        client = MongoClient(MONGO_URI)
        # Create the database for our example (we will use the same name that is in the URI)
        return client[DB_NAME]
    except Exception as e:
        print(f"Error connecting to MongoDB: {e}")
        return None

def save_data(device_id, temperature, humidity):
    db = get_database()
    if db is None:
        return

    collection = db[COLLECTION_NAME]
    
    document = {
        "timestamp": datetime.now(),
        "device_id": device_id,
        "temperature": temperature,
        "humidity": humidity
    }
    
    try:
        collection.insert_one(document)
        print(f"[MONGO] Saved: Dev={device_id}, T={temperature}, H={humidity}")
    except Exception as e:
        print(f"[MONGO] Error saving data: {e}")

def read_data(limit=5):
    db = get_database()
    if db is None:
        return

    collection = db[COLLECTION_NAME]
    
    # Get last N documents, sorted by timestamp descending
    try:
        cursor = collection.find().sort("timestamp", pymongo.DESCENDING).limit(limit)
        
        print("\n--- Recent Data from MongoDB ---")
        print(f"{'Time':<20} | {'Device':<10} | {'Temp':<6} | {'Humid':<6}")
        print("-" * 50)
        
        count = 0
        for doc in cursor:
            count += 1
            ts = doc.get('timestamp', datetime.now()).strftime("%Y-%m-%d %H:%M:%S")
            dev = doc.get('device_id', 'N/A')
            temp = doc.get('temperature', 0.0)
            hum = doc.get('humidity', 0.0)
            print(f"{ts:<20} | {dev:<10} | {temp:<6.2f} | {hum:<6.2f}")
            
        if count == 0:
            print("No data found.")
        print("-" * 50)
            
    except Exception as e:
        print(f"[MONGO] Error reading data: {e}")

def main():
    parser = argparse.ArgumentParser(description='MongoDB Handler for IoT Project')
    subparsers = parser.add_subparsers(dest='command', help='Command to run')

    # Write command
    parser_write = subparsers.add_parser('write', help='Write data to DB')
    parser_write.add_argument('device_id', type=str, help='Device ID')
    parser_write.add_argument('temperature', type=float, help='Temperature value')
    parser_write.add_argument('humidity', type=float, help='Humidity value')

    # Read command
    parser_read = subparsers.add_parser('read', help='Read data from DB')
    parser_read.add_argument('--limit', type=int, default=5, help='Number of records to read')

    args = parser.parse_args()

    if args.command == 'write':
        save_data(args.device_id, args.temperature, args.humidity)
    elif args.command == 'read':
        read_data(args.limit)
    else:
        parser.print_help()

if __name__ == "__main__":
    main()
