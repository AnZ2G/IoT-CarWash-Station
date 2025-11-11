# WebApp — Flask Management Dashboard

---

## Overview

This is the Flask-based management dashboard for the IoT Car Wash Station system.  
It provides a web interface to manage user information, adjust balance, review transaction records, and visualize recent data trends.  
The backend connects to the AWS DynamoDB database through the `boto3` library in online mode, or to a local mock database in offline mode.

---

## System Functions

- **User Management**  
  Add, delete, and modify user information, including initial balance setup.  

- **Balance Control**  
  Modify user balance directly from the interface.  

- **Transaction Review**  
  Display recent consumption or top-up records for each user.  

- **Data Overview**  
  Statistical overview of users and transactions in the dashboard.  

- **Offline Debug Mode**  
  When disconnected from AWS, a local mock database (`mock_db.py`) simulates DynamoDB behavior for testing.

---

## Directory Structure

```
WebApp/
│
├── templates/
│   ├── all_members.html      # User list page; click name to view records
│   ├── base.html             # Shared sidebar layout
│   ├── members.html          # User editing and addition page
│   └── overview.html         # Dashboard overview page
│
├── app.py                    # Main Flask entry point and route definitions
├── db.py                     # Database interface functions for DynamoDB
├── excel.py                  # Data preprocessing; imports Nayax Excel files to DB
├── mock_db.py                # Local mock database for offline use
│
└── README.md
```

---

## Usage Examples

### Offline Mode

Used when not connected to AWS.  
In `app.py`, keep the default import:

```python
import mock_db as db
```

Then run:

```bash
python app.py
```

Flask will start the local web server (default: http://127.0.0.1:5000).

---

### Online Mode (AWS DynamoDB)

1. In `app.py`, modify the import line:

   ```python
   import db
   ```

2. Configure AWS credentials using `boto3`:  
   You can set credentials in any of the following ways:
   - Environment variables (`AWS_ACCESS_KEY_ID`, `AWS_SECRET_ACCESS_KEY`, `AWS_REGION`)
   - Local AWS configuration file (`~/.aws/credentials`)
   - Hardcoded in `db.py` (not recommended for security reasons)

   Example in `db.py`:
   ```python
   import boto3

   dynamodb = boto3.resource(
       'dynamodb',
       aws_access_key_id='YOUR_ACCESS_KEY',
       aws_secret_access_key='YOUR_SECRET_KEY',
       region_name='YOUR_REGION'
   )
   ```

3. Run the application:
   ```bash
   python app.py
   ```

Flask will connect to AWS DynamoDB and use live data.

---

## Notes

- The web interface automatically loads all members and allows individual transaction review.  
- The `excel.py` file is used for data import from Nayax payment system exports.  
- AWS DynamoDB table schema should match user data and transaction fields.

---

## Recommended Requirements

### For Mock Database Version (No AWS)
```
Flask==3.0.0
```

### For AWS DynamoDB Version
```
Flask==3.0.0
boto3==1.34.0
botocore==1.34.0
```
