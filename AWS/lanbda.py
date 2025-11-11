import json
import boto3
from decimal import Decimal
from datetime import datetime, timezone
import uuid

# DynamoDB 客户端
dynamodb = boto3.client('dynamodb', region_name='ca-central-1')
# IoT 数据客户端
iot_client = boto3.client('iot-data', region_name='ca-central-1')

USERS_TABLE = 'Users'
TRANSACTIONS_TABLE = 'Transactions'

def record_transaction(user_id, amount, reason, balance_after):
    """记录交易到 Transactions 表"""
    transaction_id = str(uuid.uuid4())
    timestamp = datetime.now(timezone.utc).isoformat()
    try:
        dynamodb.put_item(
            TableName=TRANSACTIONS_TABLE,
            Item={
                'TransactionID': {'S': transaction_id},
                'UserID': {'S': user_id},
                'Amount': {'N': str(amount)},
                'Reason': {'S': reason},
                'BalanceAfter': {'N': str(balance_after)},
                'Timestamp': {'S': timestamp}
            }
        )
        return transaction_id
    except Exception as e:
        print(f"记录交易失败: {e}")
        return None

def lambda_handler(event, context):
    user_id = event.get("user_id", "Test_001")
    action = event.get("action", "query_balance")
    amount = int(event.get("amount", 0))

    # 查询当前用户余额
    try:
        response = dynamodb.get_item(
            TableName=USERS_TABLE,
            Key={'UserID': {'S': user_id}}
        )
    except Exception as e:
        print(f"DynamoDB 查询失败: {str(e)}")
        return {'statusCode': 500, 'body': json.dumps({'error': str(e)})}

    balance = 0
    last_updated = None
    if 'Item' in response and 'Balance' in response['Item']:
        balance = int(response['Item']['Balance']['N'])
        last_updated = response['Item'].get('LastUpdated', {}).get('S', None)

    payload = {}

    if action == "query_balance":
        payload = {
            'user_id': user_id,
            'balance': balance,
            'last_updated': last_updated
        }
    elif action == "deduct_balance":
        if balance >= amount:
            new_balance = balance - amount
            try:
                # 更新时间戳
                timestamp = datetime.now(timezone.utc).isoformat()

                # 更新用户余额和 LastUpdated
                dynamodb.update_item(
                    TableName=USERS_TABLE,
                    Key={'UserID': {'S': user_id}},
                    UpdateExpression='SET Balance = :b, LastUpdated = :t',
                    ExpressionAttributeValues={
                        ':b': {'N': str(new_balance)},
                        ':t': {'S': timestamp}
                    }
                )

                # 记录交易
                transaction_id = record_transaction(user_id, -amount, "CarWash", new_balance)

                payload = {
                    'status': 'success',
                    'new_balance': new_balance,
                    'transaction_id': transaction_id,
                    'last_updated': timestamp
                }
            except Exception as e:
                print(f"扣费失败: {str(e)}")
                payload = {'status': 'failed', 'message': str(e)}
        else:
            payload = {'status': 'failed', 'message': '余额不足'}
    elif action == "self_check":
        timestamp = datetime.now(timezone.utc).isoformat()
        device_status = event.get("status", "ok")
        if device_status == "fail":
            payload = {"status": "reset"}
        else:
            payload = {
                "status": "ok",
                "message": "System operational",
                "server_time": timestamp
            }
    else:
        payload = {'status': 'failed', 'message': '未知操作'}

    # 发布到 MQTT
    try:
        iot_client.publish(
            topic=f"devices/1/response",
            qos=1,
            payload=json.dumps(payload)
        )
    except Exception as e:
        print(f"Publish 失败: {str(e)}")

    return {
        'statusCode': 200,
        'body': json.dumps(payload)
    }
