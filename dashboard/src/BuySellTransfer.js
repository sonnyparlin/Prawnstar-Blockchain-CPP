import React from 'react';

// Development branch is intentionally read-only. An unsigned local HTTP request
// must never select an account and ask the node to sign a transaction.
export default function BuySellTransfer() {
    return (
        <div role="status" className="transactionSpace">
            <p>Transactions are disabled in this development release.</p>
            <small>Wallet signing and the signed transaction API are under development.</small>
        </div>
    );
}
